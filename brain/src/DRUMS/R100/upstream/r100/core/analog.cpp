#include "analog.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace r100 {

namespace {
constexpr double kStep = 1.0 / Analog::kRate; // 8 us
constexpr double kSlot = 3.2e-6;              // one DAC slot (sm300/p-06.png timing diagram)
constexpr double kOffset = 1.6e-6;            // slot instants fall on multiples of this within a step
constexpr double kPi = 3.14159265358979323846;

// Parts (service manual sm300 p-06 CPU, p-08 SY-100, p-09 PA-100; values as printed).
constexpr double kFollower = 100;                                     // R33-R42, each follower's output
constexpr double kSkR1 = 3.3e3, kSkR2 = 3.3e3, kSkC1 = 5.6e-9, kSkC2 = 2.7e-9; // R17/R18 C2/C6 (IND), R36/R37 C35/C37 (L)
constexpr double kIndC = 10e-6, kIndR = 47e3, kIndRs = 560, kEmi = 2.2e-9;   // C1, R2, R1, F1 ("222")
constexpr double kC34 = 10e-6, kR43 = 10e3, kR44 = 22e3;               // L: C34, R43; R44 from SG
constexpr double kStereoPot = 50e3;                                    // STEREO VOLUME: 50KB (R-50 SM p8)
constexpr double kC44 = 1e-6, kR50 = 22e3, kR48 = 22e3, kR49 = 220e3, kC41 = 22e-12; // U6 (L). C41 is drawn 100 pF; three units' recordings say about 22 (docs/circuit.md, 8)
constexpr double kC48 = 10e-6, kR47 = 47e3, kR33 = 10e3, kR35 = 10e3; // after U6 (L)
constexpr double kC12 = 3.9e-9, kR40 = 10e3, kR42 = 10e3;              // SY-100 metronome network
constexpr double kMetroPot = 50e3;                                     // METRONOME VOLUME: not given (guess)
constexpr double kPotEnd = 1.0;                                        // a pot's end resistance (guess)

constexpr int kAug = Analog::Section::kMaxStates + Analog::Section::kMaxIo;
using Mat = double[kAug][kAug];

// e^(M t) for an n x n matrix by scaling and squaring a Taylor series.
void expm(int n, const Mat m, double t, Mat out)
{
	double norm = 0;
	for (int i = 0; i < n; ++i) {
		double row = 0;
		for (int j = 0; j < n; ++j)
			row += std::fabs(m[i][j]);
		norm = std::max(norm, row);
	}
	int squarings = 0;
	double scale = t;
	while (norm * scale > 0.05) {
		scale /= 2;
		++squarings;
	}
	static thread_local Mat e, term, next;
	for (int i = 0; i < n; ++i)
		for (int j = 0; j < n; ++j)
			e[i][j] = term[i][j] = i == j ? 1 : 0;
	for (int k = 1; k <= 12; ++k) {
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j) {
				double s = 0;
				for (int l = 0; l < n; ++l)
					s += term[i][l] * m[l][j];
				next[i][j] = s * scale / k;
			}
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j) {
				term[i][j] = next[i][j];
				e[i][j] += next[i][j];
			}
	}
	for (int s = 0; s < squarings; ++s) {
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j) {
				double v = 0;
				for (int l = 0; l < n; ++l)
					v += e[i][l] * e[l][j];
				next[i][j] = v;
			}
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j)
				e[i][j] = next[i][j];
	}
	for (int i = 0; i < n; ++i)
		for (int j = 0; j < n; ++j)
			out[i][j] = e[i][j];
}

// phi = e^(A t) and gamma = integral over [0, t] of e^(A s) B (every input), from [[A B] [0 0]].
void hold(const Analog::Section &s, double t, double phi[16][16], double gamma[4][16])
{
	static thread_local Mat m, e;
	const int n = s.n, w = s.n + s.m;
	for (int i = 0; i < w; ++i)
		for (int j = 0; j < w; ++j)
			m[i][j] = 0;
	for (int i = 0; i < n; ++i) {
		for (int j = 0; j < n; ++j)
			m[i][j] = s.a[i][j];
		for (int j = 0; j < s.m; ++j)
			m[i][n + j] = s.b[i][j];
	}
	expm(w, m, t, e);
	for (int i = 0; i < n; ++i) {
		for (int j = 0; j < n; ++j)
			phi[i][j] = e[i][j];
		for (int j = 0; j < s.m; ++j)
			gamma[j][i] = e[i][n + j];
	}
}

void addPart(Analog::Netlist &nl, Analog::Netlist::Kind kind, const char *name, int a, int b, int c, double value)
{
	if (nl.parts >= Analog::Netlist::kMaxParts)
		return;
	auto &p = nl.part[nl.parts++];
	p.kind = kind;
	p.a = a;
	p.b = b;
	p.c = c;
	p.value = value;
	std::snprintf(p.name, sizeof p.name, "%s", name);
}
} // namespace

// --- netlists ---

int Analog::Netlist::at(const char *name)
{
	if (!std::strcmp(name, "0"))
		return 0;
	for (int i = 1; i < nodes; ++i)
		if (!std::strcmp(node[i], name))
			return i;
	if (nodes >= kMaxNodes)
		return 0;
	std::snprintf(node[nodes], sizeof node[0], "%s", name);
	return nodes++;
}

void Analog::Netlist::r(const char *name, const char *a, const char *b, double ohms)
{
	addPart(*this, kR, name, at(a), at(b), 0, ohms);
}

void Analog::Netlist::c(const char *name, const char *a, const char *b, double farads)
{
	addPart(*this, kC, name, at(a), at(b), 0, farads);
	++states;
}

void Analog::Netlist::in(const char *name, const char *a)
{
	addPart(*this, kIn, name, at(a), 0, 0, double(inputs++));
}

void Analog::Netlist::opamp(const char *name, const char *plus, const char *minus, const char *out)
{
	addPart(*this, kOpamp, name, at(plus), at(minus), at(out), 0);
}

void Analog::Netlist::out(const char *name, const char *a)
{
	if (outputs >= kMaxIo)
		return;
	output[outputs] = at(a);
	std::snprintf(outputName[outputs], sizeof outputName[0], "%s", name);
	++outputs;
}

Analog::Netlist Analog::individualNetlist()
{
	// IND 1 (the others alike): follower R34 100, R17 3.3K, C2 5,600 pF to U1's output, R18 3.3K,
	// C6 2,700 pF to ground, U1 (TL072) follower; C1 10 uF, R2 47K to ground, R1 560, F1 2,200 pF.
	Netlist n;
	std::snprintf(n.node[0], sizeof n.node[0], "0");
	n.in("Vhold", "hold");
	n.r("Rfol", "hold", "j10", kFollower);
	n.r("R17", "j10", "a", kSkR1);
	n.c("C2", "a", "o", kSkC1);
	n.r("R18", "a", "b", kSkR2);
	n.c("C6", "b", "0", kSkC2);
	n.opamp("U1", "b", "o", "o");
	n.c("C1", "o", "e", kIndC);
	n.r("R2", "e", "0", kIndR);
	n.r("R1", "e", "jack", kIndRs);
	n.c("F1", "jack", "0", kEmi);
	n.out("jack", "jack");
	return n;
}

Analog::Netlist Analog::mixNetlist(double volume, double metroVolume, bool metroPlugged)
{
	volume = std::clamp(volume, 0.0, 1.0);
	metroVolume = std::clamp(metroVolume, 0.0, 1.0);
	Netlist n;
	std::snprintf(n.node[0], sizeof n.node[0], "0");
	// the METRONOME jack's normally closed contact: SG is the pot's wiper until a plug opens it
	const char *sg = metroPlugged ? "sg" : "m";
	struct Side {
		const char *hold, *fol, *r1, *c1, *r2, *c2, *u5, *c34, *r43, *vrTop, *vrBot, *r44, *c44, *r50, *u6, *r48, *r49, *c41;
		const char *nh, *nj, *na, *no, *nb, *nc, *nn, *nw, *nd, *ne, *nf, *out;
	};
	// R first (the input order follows the slots: R, L, then the metronome)
	const Side sides[2] = {
		{"Vhold_r", "Rfol_r", "R41", "C38", "R38", "C36", "U5B", "C40", "R42", "VR1RT", "VR1RB", "R45", "C45", "R52", "U6B", "R53", "R51", "C43",
		 "hr", "jr", "ar", "or", "br", "cr", "nr", "wr", "dr", "er", "fr", "U6R"},
		{"Vhold_l", "Rfol_l", "R36", "C35", "R37", "C37", "U5A", "C34", "R43", "VR1LT", "VR1LB", "R44", "C44", "R50", "U6A", "R48", "R49", "C41",
		 "hl", "jl", "al", "ol", "bl", "cl", "nl", "wl", "dl", "el", "fl", "U6L"},
	};
	for (const auto &s : sides) {
		n.in(s.hold, s.nh);
		n.r(s.fol, s.nh, s.nj, kFollower);
		n.r(s.r1, s.nj, s.na, kSkR1);
		n.c(s.c1, s.na, s.no, kSkC1);
		n.r(s.r2, s.na, s.nb, kSkR2);
		n.c(s.c2, s.nb, "0", kSkC2);
		n.opamp(s.u5, s.nb, s.no, s.no);
		n.c(s.c34, s.no, s.nc, kC34);
		n.r(s.r43, s.nc, s.nn, kR43);
		n.r(s.vrTop, s.nn, s.nw, (1 - volume) * kStereoPot + kPotEnd);
		n.r(s.vrBot, s.nw, "0", volume * kStereoPot + kPotEnd);
		n.r(s.r44, s.nn, sg, kR44);
		n.c(s.c44, s.nw, s.nd, kC44);
		n.r(s.r50, s.nd, "0", kR50);
		n.opamp(s.u6, s.nd, s.ne, s.nf);
		n.r(s.r48, s.ne, "0", kR48);
		n.r(s.r49, s.ne, s.nf, kR49);
		n.c(s.c41, s.ne, s.nf, kC41);
	}
	// the metronome: C12 + R40 from gate 1, C13 + R41 from gate 2 (equal), R42 10K to ground at
	// their junction. Equal branches: the junction sees only the gates' mean, through both
	// branches in parallel (7,800 pF, 5K); their difference circulates between the gates.
	n.in("Vgates", "q");
	n.c("C12C13", "q", "qm", 2 * kC12);
	n.r("R40R41", "qm", "s", kR40 / 2);
	n.r("R42M", "s", "0", kR42);
	n.r("VR2T", "s", "m", (1 - metroVolume) * kMetroPot + kPotEnd);
	n.r("VR2B", "m", "0", metroVolume * kMetroPot + kPotEnd);
	if (metroPlugged)
		n.at("sg");
	n.out("U6L", "fl");
	n.out("U6R", "fr");
	n.out("METRO", "m");
	return n;
}

// --- nodal analysis ---

Analog::Section Analog::build(const Netlist &nl)
{
	Section s;
	s.n = std::min(nl.states, Section::kMaxStates);
	s.m = std::min(nl.inputs, Section::kMaxIo);
	s.p = std::min(nl.outputs, Section::kMaxIo);
	int opamps = 0;
	for (int k = 0; k < nl.parts; ++k)
		opamps += nl.part[k].kind == Netlist::kOpamp;
	const int nv = nl.nodes - 1;
	const int size = nv + s.n + s.m + opamps;
	constexpr int kMaxU = Netlist::kMaxNodes + Section::kMaxStates + 2 * Section::kMaxIo;
	if (nl.states > Section::kMaxStates || nl.inputs > Section::kMaxIo || size > kMaxU) {
		s.ok = false;
		return s;
	}
	static thread_local double m[kMaxU][kMaxU];
	static thread_local double cap[Section::kMaxStates];
	for (int i = 0; i < size; ++i)
		for (int j = 0; j < size; ++j)
			m[i][j] = 0;
	auto v = [](int node) { return node - 1; };
	int ci = 0, oi = 0;
	for (int k = 0; k < nl.parts; ++k) {
		const auto &p = nl.part[k];
		switch (p.kind) {
		case Netlist::kR: {
			const double g = 1.0 / p.value;
			if (p.a)
				m[v(p.a)][v(p.a)] += g;
			if (p.b)
				m[v(p.b)][v(p.b)] += g;
			if (p.a && p.b) {
				m[v(p.a)][v(p.b)] -= g;
				m[v(p.b)][v(p.a)] -= g;
			}
			break;
		}
		case Netlist::kC: {
			// a source of the capacitor's voltage; its current (leaving a) charges it
			const int row = nv + ci;
			cap[ci++] = p.value;
			if (p.a) {
				m[row][v(p.a)] += 1;
				m[v(p.a)][row] += 1;
			}
			if (p.b) {
				m[row][v(p.b)] -= 1;
				m[v(p.b)][row] -= 1;
			}
			break;
		}
		case Netlist::kIn: {
			const int row = nv + s.n + int(p.value);
			m[row][v(p.a)] += 1;
			m[v(p.a)][row] += 1;
			break;
		}
		case Netlist::kOpamp: {
			// ideal: its inputs equal, its output takes whatever current
			const int row = nv + s.n + s.m + oi++;
			if (p.a)
				m[row][v(p.a)] += 1;
			if (p.b)
				m[row][v(p.b)] -= 1;
			m[v(p.c)][row] += 1;
			break;
		}
		}
	}
	// LU with partial pivoting
	static thread_local int perm[kMaxU];
	for (int i = 0; i < size; ++i)
		perm[i] = i;
	for (int k = 0; k < size; ++k) {
		int piv = k;
		for (int i = k + 1; i < size; ++i)
			if (std::fabs(m[i][k]) > std::fabs(m[piv][k]))
				piv = i;
		if (std::fabs(m[piv][k]) < 1e-15) {
			s.ok = false;
			return s;
		}
		if (piv != k) {
			for (int j = 0; j < size; ++j)
				std::swap(m[k][j], m[piv][j]);
			std::swap(perm[k], perm[piv]);
		}
		for (int i = k + 1; i < size; ++i) {
			const double f = m[i][k] / m[k][k];
			m[i][k] = f;
			for (int j = k + 1; j < size; ++j)
				m[i][j] -= f * m[k][j];
		}
	}
	static thread_local double rhs[kMaxU], x[kMaxU];
	for (int e = 0; e < s.n + s.m; ++e) {
		for (int i = 0; i < size; ++i)
			rhs[i] = perm[i] == nv + e ? 1.0 : 0.0;
		for (int i = 0; i < size; ++i) {
			double t = rhs[i];
			for (int j = 0; j < i; ++j)
				t -= m[i][j] * x[j];
			x[i] = t;
		}
		for (int i = size - 1; i >= 0; --i) {
			double t = x[i];
			for (int j = i + 1; j < size; ++j)
				t -= m[i][j] * x[j];
			x[i] = t / m[i][i];
		}
		for (int k = 0; k < s.n; ++k) {
			const double dx = x[nv + k] / cap[k];
			if (e < s.n)
				s.a[k][e] = dx;
			else
				s.b[k][e - s.n] = dx;
		}
		for (int o = 0; o < s.p; ++o) {
			const double y = nl.output[o] ? x[v(nl.output[o])] : 0.0;
			if (e < s.n)
				s.c[o][e] = y;
			else
				s.d[o][e - s.n] = y;
		}
	}
	return s;
}

Analog::Section Analog::antiAlias()
{
	// two biquads (Q 0.5412, 1.3066): y' = w z, z' = w (u - y - z / Q)
	const double w = 2 * kPi * kAntiAlias;
	const double q[2] = {1.0 / (2 * std::cos(kPi / 8)), 1.0 / (2 * std::cos(3 * kPi / 8))};
	Section s;
	s.n = 4;
	s.m = 1;
	s.p = 1;
	for (int k = 0; k < 2; ++k) {
		const int y = 2 * k, z = 2 * k + 1;
		s.a[y][z] = w;
		s.a[z][y] = -w;
		s.a[z][z] = -w / q[k];
		if (k == 0)
			s.b[z][0] = w;
		else
			s.a[z][0] = w; // driven by the first biquad's output
	}
	s.c[0][2] = 1;
	return s;
}

Analog::Section Analog::withAntiAlias(const Section &mix)
{
	// the metronome input (the last) through the low-pass: its states after the network's
	const Section aa = antiAlias();
	Section s;
	const int n0 = mix.n, q = mix.m - 1;
	s.n = n0 + aa.n;
	s.m = mix.m;
	s.p = mix.p;
	s.ok = mix.ok;
	for (int i = 0; i < n0; ++i) {
		for (int j = 0; j < n0; ++j)
			s.a[i][j] = mix.a[i][j];
		for (int j = 0; j < aa.n; ++j)
			s.a[i][n0 + j] = mix.b[i][q] * aa.c[0][j];
		for (int j = 0; j < q; ++j)
			s.b[i][j] = mix.b[i][j];
	}
	for (int i = 0; i < aa.n; ++i) {
		for (int j = 0; j < aa.n; ++j)
			s.a[n0 + i][n0 + j] = aa.a[i][j];
		s.b[n0 + i][q] = aa.b[i][0];
	}
	for (int o = 0; o < mix.p; ++o) {
		for (int j = 0; j < n0; ++j)
			s.c[o][j] = mix.c[o][j];
		for (int j = 0; j < aa.n; ++j)
			s.c[o][n0 + j] = mix.d[o][q] * aa.c[0][j];
		for (int j = 0; j < q; ++j)
			s.d[o][j] = mix.d[o][j];
	}
	return s;
}

double Analog::ivConverter(double volts)
{
	// TP100 = I x R52 while U45's output (I x (R46 + R52)) is within its swing; past it the output
	// sits at the swing and TP100 = swing - I x R46. Centred on the DAC's mid-scale (7.8 V).
	// (the linear part passed through untouched, so a code of 0 stays exactly 0)
	const double clipped = kIvSwing - (volts + kDacVolts) / kR52 * kR46 - kDacVolts;
	return std::max(std::min(volts, clipped), -kDacVolts);
}

double Analog::outputCoupling()
{
	return kC48 * (kR47 * (kR33 + kR35) / (kR47 + kR33 + kR35));
}

// --- discretisation ---

namespace {
// phi(k delta) and gamma(k delta) for k = 0 .. steps: phi((k+1) delta) = phi(k delta) phi(delta),
// gamma((k+1) delta) = gamma(k delta) + phi(k delta) gamma(delta); visit(k, phi, gamma) at each.
template <class F> void recurse(const Analog::Section &s, double delta, int steps, F &&visit)
{
	static thread_local double phiD[16][16], gamD[4][16], phiK[16][16], gamK[4][16], tmp[16][16];
	const int n = s.n;
	hold(s, delta, phiD, gamD);
	for (int i = 0; i < n; ++i) {
		for (int j = 0; j < n; ++j)
			phiK[i][j] = i == j ? 1 : 0;
		for (int j = 0; j < s.m; ++j)
			gamK[j][i] = 0;
	}
	visit(0, phiK, gamK);
	for (int k = 1; k <= steps; ++k) {
		for (int j = 0; j < s.m; ++j) {
			double add[16];
			for (int i = 0; i < n; ++i) {
				double v = 0;
				for (int l = 0; l < n; ++l)
					v += phiK[i][l] * gamD[j][l];
				add[i] = v;
			}
			for (int i = 0; i < n; ++i)
				gamK[j][i] += add[i];
		}
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j) {
				double v = 0;
				for (int l = 0; l < n; ++l)
					v += phiK[i][l] * phiD[l][j];
				tmp[i][j] = v;
			}
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j)
				phiK[i][j] = tmp[i][j];
		visit(k, phiK, gamK);
	}
}
} // namespace

void Analog::discretise(const Section &s, int nMain, int edgeInput, Discrete &d)
{
	d = Discrete{};
	d.n = s.n;
	d.m = s.m;
	d.p = s.p;
	d.nMain = nMain;
	d.edgeInput = edgeInput;
	const int n = s.n;
	constexpr int kSub = kOffsets; // h = 5 x 1.6 us
	recurse(s, kStep / kSub, kSub, [&](int k, const double (&phiK)[16][16], const double (&gamK)[4][16]) {
		// gk[offset] = gamma(h - offset delta): k = kSub - offset
		const int offset = kSub - k;
		if (offset >= 0 && offset < kOffsets)
			for (int j = 0; j < s.m; ++j)
				for (int i = 0; i < n; ++i)
					d.gk[j][offset][i] = gamK[j][i];
		if (k == kSub) {
			for (int i = 0; i < n; ++i)
				for (int j = 0; j < n; ++j)
					d.phi[i][j] = phiK[i][j];
			for (int j = 0; j < s.m; ++j)
				for (int i = 0; i < n; ++i)
					d.gamma[j][i] = gamK[j][i];
		}
	});
	for (int o = 0; o < s.p; ++o) {
		for (int i = 0; i < n; ++i)
			d.c[o][i] = s.c[o][i];
		for (int j = 0; j < s.m; ++j)
			d.d[o][j] = s.d[o][j];
	}
}

void Analog::edgeTable(const Section &s, Discrete &d)
{
	const int q = d.edgeInput, n = s.n;
	if (q < 0)
		return;
	recurse(s, kStep / kGrid, kGrid, [&](int k, const double (&phiK)[16][16], const double (&gamK)[4][16]) {
		for (int i = 0; i < n; ++i) {
			d.grid[k][i] = gamK[q][i];
			double v = 0;
			for (int l = 0; l < n; ++l)
				v += phiK[i][l] * s.b[l][q];
			d.slope[k][i] = v;
		}
	});
}

// --- running ---

Analog::Analog()
{
	discretise(build(individualNetlist()), 4, -1, m_individual);
	m_couplingA = std::exp(-kStep / outputCoupling());
	rebuildMix();
	m_sinceBuild = kRebuildFrames; // the first control changes apply at the first frame
}

void Analog::reset()
{
	m_ind = {};
	m_state = Mix{};
	m_metronome.reset();
}

void Analog::rebuildMix()
{
	const Section mix = build(mixNetlist(m_volume, m_metroVolume, m_metroPlugged));
	m_mixSection = withAntiAlias(mix);
	discretise(m_mixSection, mix.n, mix.m - 1, m_mix);
	m_edgesReady = false;
	m_pending = false;
	m_sinceBuild = 0;
}

void Analog::requestRebuild()
{
	// the next frame applies every change since the last (at most one rebuild per kRebuildFrames)
	m_pending = true;
}

void Analog::setVolume(double position)
{
	position = std::clamp(position, 0.0, 1.0);
	if (position == m_volume)
		return;
	m_volume = position;
	requestRebuild();
}

void Analog::setMetronomeVolume(double position)
{
	position = std::clamp(position, 0.0, 1.0);
	if (position == m_metroVolume)
		return;
	m_metroVolume = position;
	requestRebuild();
}

void Analog::setMetronomePlugged(bool plugged)
{
	if (plugged == m_metroPlugged)
		return;
	m_metroPlugged = plugged;
	requestRebuild();
}

void Analog::frame(const int32_t codes[Pcm::kOutputs], float out[kAnalogOversample][kMix + kIndividual], bool individuals,
				   uint8_t met, float metro[kAnalogOversample])
{
	constexpr double kVoltsPerCode = kDacVolts / Pcm::kFullScale;
	if (m_sinceBuild < kRebuildFrames)
		++m_sinceBuild;
	if (m_pending && m_sinceBuild >= kRebuildFrames)
		rebuildMix();

	// INDIVIDUAL 1-8: each held at its slot's instant
	if (individuals) {
		const Discrete &d = m_individual;
		for (int i = 0; i < kIndividual; ++i) {
			const int o = Pcm::kInd1 + i;
			auto &ch = m_ind[size_t(i)];
			const double u1 = ivConverter(-double(codes[o]) * kVoltsPerCode);
			const double t = o * kSlot;
			const int changeStep = int(t / kStep + 1e-9);
			const int k = int(std::lround((t - changeStep * kStep) / kOffset));
			for (int step = 0; step < kAnalogOversample; ++step) {
				double nx[4];
				for (int r = 0; r < 4; ++r) {
					double v = d.gamma[0][r] * ch.held;
					for (int j = 0; j < 4; ++j)
						v += d.phi[r][j] * ch.x[j];
					if (step == changeStep)
						v += d.gk[0][k][r] * (u1 - ch.held);
					nx[r] = v;
				}
				for (int r = 0; r < 4; ++r)
					ch.x[r] = nx[r];
				if (step == changeStep)
					ch.held = u1;
				double y = d.d[0][0] * ch.held;
				for (int j = 0; j < 4; ++j)
					y += d.c[0][j] * ch.x[j];
				out[step][kMix + i] = float(y);
			}
		}
	} else {
		// nobody listens: the outputs rest (back on, they start as a cable plugged in does)
		m_ind = {};
		for (int step = 0; step < kAnalogOversample; ++step)
			for (int j = kMix; j < kMix + kIndividual; ++j)
				out[step][j] = 0;
	}

	// the metronome's gate edges in this frame
	Metronome::Edge edges[Metronome::kMaxEdges];
	const int nEdges = m_metronome.run(uint8_t(met & 3), kAnalogOversample * kStep, edges);

	// L, R and the metronome: R held at the frame's start, L at its last slot (28.8 us)
	Mix &m = m_state;
	const Discrete &d = m_mix;
	const double uNew[2] = {ivConverter(-double(codes[Pcm::kR]) * kVoltsPerCode),
							ivConverter(-double(codes[Pcm::kL]) * kVoltsPerCode)};
	int changeStep[2], offset[2];
	for (int s = 0; s < 2; ++s) {
		const double t = (s == 0 ? Pcm::kR : Pcm::kL) * kSlot;
		changeStep[s] = int(t / kStep + 1e-9);
		offset[s] = int(std::lround((t - changeStep[s] * kStep) / kOffset));
	}
	if (nEdges > 0) {
		m.active = 1;
		if (!m_edgesReady) {
			edgeTable(m_mixSection, m_mix);
			m_edgesReady = true;
		}
	}
	const int n = m.active ? d.n : d.nMain;
	const int q = d.edgeInput;
	int e = 0;
	for (int step = 0; step < kAnalogOversample; ++step) {
		double nx[kMaxN];
		for (int r = 0; r < n; ++r) {
			double v = d.gamma[0][r] * m.held[0] + d.gamma[1][r] * m.held[1];
			if (m.active)
				v += d.gamma[q][r] * m.q;
			for (int j = 0; j < n; ++j)
				v += d.phi[r][j] * m.x[j];
			nx[r] = v;
		}
		for (int s = 0; s < 2; ++s)
			if (step == changeStep[s]) {
				const double du = uNew[s] - m.held[s];
				for (int r = 0; r < n; ++r)
					nx[r] += d.gk[s][offset[s]][r] * du;
				m.held[s] = uNew[s];
			}
		for (; e < nEdges && (step == kAnalogOversample - 1 || edges[e].t < (step + 1) * kStep); ++e) {
			// the gates' mean steps by half the gate's swing; gamma(h - tau) from the table
			const double dq = edges[e].level - 0.5 * Metronome::kVcc;
			const double rest = std::clamp((step + 1) * kStep - edges[e].t, 0.0, kStep) / (kStep / kGrid);
			const int g = std::min(int(rest), kGrid - 1);
			const double f = rest - g, f2 = f * f, f3 = f2 * f;
			const double h00 = 2 * f3 - 3 * f2 + 1, h10 = f3 - 2 * f2 + f, h01 = -2 * f3 + 3 * f2, h11 = f3 - f2;
			const double dt = kStep / kGrid;
			for (int r = 0; r < n; ++r)
				nx[r] += dq * (h00 * d.grid[g][r] + h10 * dt * d.slope[g][r] + h01 * d.grid[g + 1][r] + h11 * dt * d.slope[g + 1][r]);
			m.q += dq;
		}
		for (int r = 0; r < n; ++r)
			m.x[r] = nx[r];
		double y[3];
		for (int o = 0; o < 3; ++o) {
			double v = d.d[o][0] * m.held[0] + d.d[o][1] * m.held[1] + d.d[o][q] * m.q;
			for (int j = 0; j < n; ++j)
				v += d.c[o][j] * m.x[j];
			y[o] = v;
		}
		// U6 at its rails, C48/C42 into 47K || (10K + 10K), the 10K/10K divider to the jacks
		float jack[2];
		for (int s = 0; s < 2; ++s) {
			const double f = std::clamp(y[s], -kRail, kRail);
			m.v48[s] = m_couplingA * m.v48[s] + (1 - m_couplingA) * 0.5 * (m.f[s] + f);
			m.f[s] = f;
			jack[s] = float(0.5 * (f - m.v48[s]));
		}
		m.metro = y[2];
		if (!m_rightPlugged)
			jack[0] = jack[1] = 0.5f * (jack[0] + jack[1]);
		out[step][0] = jack[0];
		out[step][1] = jack[1];
		if (metro)
			metro[step] = float(y[2]);
	}
	// no subnormals in the states (they cost x86 a trap each)
	for (auto &ch : m_ind)
		for (double &x : ch.x)
			if (std::fabs(x) < 1e-30)
				x = 0;
	for (int r = 0; r < d.nMain; ++r)
		if (std::fabs(m.x[r]) < 1e-30)
			m.x[r] = 0;
	// the anti-alias states die away after the last edge: exact zeros from then on
	if (m.active && m.q == 0) {
		double big = 0;
		for (int r = d.nMain; r < d.n; ++r)
			big = std::max(big, std::fabs(m.x[r]));
		if (big < 1e-30) {
			for (int r = d.nMain; r < d.n; ++r)
				m.x[r] = 0;
			m.active = 0;
		}
	}
}

bool Analog::steady(double eps) const
{
	if (m_metronome.busy() || m_state.active || m_state.q != 0)
		return false;
	const double slack = eps * kCouplingSlack;
	for (const auto &ch : m_ind) {
		if (std::fabs(ch.held) > eps)
			return false;
		for (int r = 0; r < m_individual.n; ++r)
			if (std::fabs(ch.x[r]) > slack)
				return false;
	}
	const Mix &m = m_state;
	for (int s = 0; s < 2; ++s)
		if (std::fabs(m.held[s]) > eps || std::fabs(m.f[s]) > slack || std::fabs(m.v48[s]) > slack)
			return false;
	for (int r = 0; r < m_mix.n; ++r)
		if (std::fabs(m.x[r]) > slack)
			return false;
	return std::fabs(m.metro) <= slack;
}

void Analog::io(StateIo &s)
{
	for (auto &ch : m_ind) {
		s.io(ch.x);
		s.io(ch.held);
	}
	Mix &m = m_state;
	s.io(m.x);
	s.io(m.held);
	s.io(m.q);
	s.io(m.active);
	s.io(m.f);
	s.io(m.v48);
	s.io(m.metro);
	m_metronome.io(s);
	// a warm load runs on the controls as they stand now
	if (!s.saving() && m_pending)
		rebuildMix();
}

} // namespace r100
