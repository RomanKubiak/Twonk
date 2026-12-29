#include "metronome.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace r100 {

namespace {
constexpr double kNone = std::numeric_limits<double>::infinity();
constexpr double kClampHigh = Metronome::kVcc + Metronome::kDiode;
constexpr double kClampLow = -Metronome::kDiode;
} // namespace

void Metronome::reset()
{
	m_line[0] = Line{};
	m_line[1] = Line{};
}

bool Metronome::busy() const
{
	for (const auto &l : m_line)
		if (l.on || !l.p || std::fabs(l.m - kVcc) > 1e-9)
			return true;
	return false;
}

// T, the timing node, as the divider R30 (to gate A's output P) / R29 (to M) sets it unclamped.
static double nodeT(double p, double m, int line)
{
	const double r30 = Metronome::kR30[line], r29 = Metronome::kR29[line];
	return (p * r29 + m * r30) / (r29 + r30);
}

void Metronome::advance(Line &l, int line, double dt) const
{
	if (dt <= 0)
		return;
	const double r30 = kR30[line], r29 = kR29[line], c = kC10[line];
	const double p = l.p ? kVcc : 0.0;
	const double t = nodeT(p, l.m, line);
	if (t > kClampHigh + 1e-12 || t < kClampLow - 1e-12) {
		// clamped: T held at the diode, the capacitor discharges through R29 alone
		const double tc = t > kClampHigh ? kClampHigh : kClampLow;
		l.m = tc + (l.m - tc) * std::exp(-dt / (r29 * c));
	} else {
		l.m = p + (l.m - p) * std::exp(-dt / ((r29 + r30) * c));
	}
}

double Metronome::nextSwitch(const Line &l, int line) const
{
	const double r30 = kR30[line], r29 = kR29[line], c = kC10[line];
	const double p = l.p ? kVcc : 0.0;
	const double t = nodeT(p, l.m, line);
	if (t > kClampHigh + 1e-12 || t < kClampLow - 1e-12) {
		const double tc = t > kClampHigh ? kClampHigh : kClampLow;
		const double mRel = (tc * (r29 + r30) - p * r29) / r30; // where T comes off the clamp
		const double ratio = (l.m - tc) / (mRel - tc);
		return ratio > 1 ? r29 * c * std::log(ratio) : 0.0;
	}
	if (!l.on)
		return kNone;
	const double mSwitch = (kThreshold * (r29 + r30) - p * r29) / r30; // T at the threshold
	const double ratio = (l.m - p) / (mSwitch - p);
	if (!(ratio > 1))
		return 0.0; // at or past the threshold: switch now
	return (r29 + r30) * c * std::log(ratio);
}

int Metronome::run(uint8_t lines, double duration, Edge edges[kMaxEdges])
{
	int n = 0;
	auto emit = [&](double t, int line, double level) {
		if (n < kMaxEdges)
			edges[n++] = {t, line, level};
	};
	for (int k = 0; k < 2; ++k) {
		Line &l = m_line[k];
		const uint8_t in = (lines >> k) & 1;
		double t = 0;
		if (in && !l.in) {
			// B's rising edge (A low): the one-shot fires, or restarts if running
			l.timer = kPulse;
			if (!l.on) {
				l.on = 1;
				const double p = l.p ? kVcc : 0.0;
				if (l.p && std::clamp(nodeT(p, l.m, k), kClampLow, kClampHigh) > kThreshold) {
					l.p = 0; // gate A now inverts T, which sits high: its output falls, Q rises
					l.m += kVcc;
					emit(0, k, kVcc);
				}
			}
		}
		l.in = in;
		for (int guard = 0; t < duration && guard < 64; ++guard) {
			const double dtOff = l.on ? l.timer : kNone;
			const double dtSw = nextSwitch(l, k);
			const double dt = std::min({duration - t, dtOff, dtSw});
			const double p0 = l.p ? kVcc : 0.0;
			const double t0 = nodeT(p0, l.m, k);
			const bool clamped = t0 > kClampHigh + 1e-12 || t0 < kClampLow - 1e-12;
			const double tc = t0 > kClampHigh ? kClampHigh : kClampLow;
			advance(l, k, dt);
			t += dt;
			if (l.on)
				l.timer -= dt;
			if (l.on && dt == dtOff) {
				// the one-shot ends: gate A's output is forced high, Q falls if it was high
				l.on = 0;
				l.timer = 0;
				if (!l.p) {
					l.p = 1;
					l.m -= kVcc;
					emit(t, k, 0);
				}
			} else if (dt == dtSw) {
				if (clamped) {
					// came off the clamp: land exactly on its edge and go on unclamped
					l.m = (tc * (kR29[k] + kR30[k]) - p0 * kR29[k]) / kR30[k];
				} else if (l.on) {
					// T crossed the threshold: gate A switches, gate B follows, M moves with Q
					l.p = !l.p;
					l.m += l.p ? -kVcc : kVcc;
					emit(t, k, l.p ? 0.0 : kVcc);
				}
			}
		}
		if (!l.on && l.p && std::fabs(l.m - kVcc) < 1e-9)
			l.m = kVcc;
	}
	std::sort(edges, edges + n, [](const Edge &a, const Edge &b) { return a.t < b.t || (a.t == b.t && a.line < b.line); });
	return n;
}

double Metronome::firstHalfPeriod(int line)
{
	Metronome m;
	Edge e[kMaxEdges];
	double t = 0, first = -1;
	for (int i = 0; i < 100 && first < 0; ++i) {
		const int n = m.run(uint8_t(1 << line), 1e-6, e);
		for (int k = 0; k < n; ++k)
			if (e[k].t + t > 0 && first < 0 && e[k].level == 0)
				first = t + e[k].t;
		t += 1e-6;
	}
	return first;
}

double Metronome::steadyHalfPeriod(int line)
{
	Metronome m;
	Edge e[kMaxEdges];
	double t = 0, last = -1, period = -1;
	for (int i = 0; i < 1000; ++i) {
		const int n = m.run(uint8_t(1 << line), 1e-6, e);
		for (int k = 0; k < n; ++k) {
			const double te = t + e[k].t;
			if (last >= 0)
				period = te - last;
			last = te;
		}
		t += 1e-6;
	}
	return period;
}

void Metronome::io(StateIo &s)
{
	for (auto &l : m_line) {
		s.io(l.in);
		s.io(l.on);
		s.io(l.p);
		s.io(l.timer);
		s.io(l.m);
	}
}

} // namespace r100
