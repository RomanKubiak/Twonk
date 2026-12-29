#include "Net.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ms {

namespace {
constexpr double gmin = 1e-12;    ///< every node's leak to ground, as SPICE's gmin
constexpr double offLeak = 1e-12; ///< a dark neon's conductance
constexpr double tolerance = 1e-6;
constexpr double stepLimit = 25.0; ///< the most any node moves in one Newton iteration (volts): longer steps are shortened whole
}  // namespace

int Net::node(const char* name)
{
    names.emplace_back(name);
    dirty = true;
    return static_cast<int>(names.size()) - 1;
}

int Net::source(const char* name, double volts)
{
    sourceNames.emplace_back(name);
    sourceV.push_back(volts);
    return -2 - (static_cast<int>(sourceV.size()) - 1);
}

int Net::resistor(int a, int b, double ohms)
{
    resistors.push_back({a, b, ohms, 1.0 / ohms});
    dirty = true;
    return static_cast<int>(resistors.size()) - 1;
}

int Net::capacitor(int a, int b, double farads)
{
    caps.push_back({a, b, farads});
    dirty = true;
    return static_cast<int>(caps.size()) - 1;
}

int Net::neon(const char* name, int a, int b, const Neon& lamp)
{
    neons.push_back({a, b, lamp, name});
    return static_cast<int>(neons.size()) - 1;
}

void Net::setResistor(int h, double ohms)
{
    auto& r = resistors[static_cast<std::size_t>(h)];
    if (r.value != ohms) r.value = ohms, r.g = 1.0 / ohms, dirty = true;
}

void Net::setCapacitor(int h, double farads)
{
    auto& c = caps[static_cast<std::size_t>(h)];
    if (c.c != farads) c.c = farads, dirty = true;
}

double Net::neonCurrent(int h) const
{
    const auto& l = neons[static_cast<std::size_t>(h)];
    const double vab = v(l.a) - v(l.b);
    return l.on ? (vab - l.n.maintain) / l.n.resistance : vab * offLeak;
}

std::string Net::nodeName(int k) const
{
    if (k == gnd) return "0";
    if (k >= 0) return names[static_cast<std::size_t>(k)];
    return sourceNames[static_cast<std::size_t>(-2 - k)];
}

// ---------------------------------------------------------------------------------------------

bool Net::factor(std::vector<double>& m, std::vector<int>& piv, int N)
{
    for (int c = 0; c < N; ++c) {
        int best = c;
        double big = std::fabs(m[static_cast<std::size_t>(c * N + c)]);
        for (int r = c + 1; r < N; ++r) {
            const double v = std::fabs(m[static_cast<std::size_t>(r * N + c)]);
            if (v > big) big = v, best = r;
        }
        piv[static_cast<std::size_t>(c)] = best;
        if (big < 1e-300 || !std::isfinite(big)) return false;
        if (best != c)
            for (int k = 0; k < N; ++k) std::swap(m[static_cast<std::size_t>(c * N + k)], m[static_cast<std::size_t>(best * N + k)]);
        double* rowC = &m[static_cast<std::size_t>(c * N)];
        const double inv = 1.0 / rowC[c];
        rowC[c] = inv;   // kept inverted: the back substitution multiplies
        for (int r = c + 1; r < N; ++r) {
            double* row = &m[static_cast<std::size_t>(r * N)];
            const double q = row[c] * inv;
            row[c] = q;
            if (q == 0.0) continue;
            for (int k = c + 1; k < N; ++k) row[k] -= q * rowC[k];
        }
    }
    return true;
}

void Net::backSolve(const std::vector<double>& m, const std::vector<int>& piv, int N, double* v)
{
    for (int c = 0; c < N; ++c) {
        const int q = piv[static_cast<std::size_t>(c)];
        if (q != c) std::swap(v[c], v[q]);
        const double* row = &m[static_cast<std::size_t>(c * N)];
        for (int k = 0; k < c; ++k) v[c] -= row[k] * v[k];
    }
    for (int c = N - 1; c >= 0; --c) {
        const double* row = &m[static_cast<std::size_t>(c * N)];
        double t = v[c];
        for (int k = c + 1; k < N; ++k) t -= row[k] * v[k];
        v[c] = t * row[c];
    }
}

void Net::reduce(bool dc)
{
    ++reductions;
    haveLu = false;
    const auto N = static_cast<std::size_t>(n);
    std::fill(g.begin(), g.end(), 0.0);
    for (std::size_t i = 0; i < N; ++i) g[i * N + i] = gmin;
    auto stamp = [&](int pa, int pb, double c) {
        if (pa >= 0) g[static_cast<std::size_t>(pa) * N + static_cast<std::size_t>(pa)] += c;
        if (pb >= 0) g[static_cast<std::size_t>(pb) * N + static_cast<std::size_t>(pb)] += c;
        if (pa >= 0 && pb >= 0) {
            g[static_cast<std::size_t>(pa) * N + static_cast<std::size_t>(pb)] -= c;
            g[static_cast<std::size_t>(pb) * N + static_cast<std::size_t>(pa)] -= c;
        }
    };
    for (const auto& e : resistors) stamp(e.a, e.b, e.g);
    for (auto& c : caps) c.g = 2.0 * c.c / dt;
    if (!dc)
        for (const auto& c : caps) stamp(c.a, c.b, c.g);
    for (const auto& l : neons) stamp(l.a, l.b, l.on ? 1.0 / l.n.resistance : offLeak);
    // Gll^-1, column by column
    const auto L = static_cast<std::size_t>(nl), K = static_cast<std::size_t>(nn);
    std::vector<double>& gll = jac;   // borrowed: sized max(nn, nl)^2
    for (std::size_t i = 0; i < L; ++i)
        for (std::size_t j = 0; j < L; ++j) gll[i * L + j] = g[static_cast<std::size_t>(goneNodes[i]) * N + static_cast<std::size_t>(goneNodes[j])];
    if (nl > 0) {
        factor(gll, permL, nl);
        for (std::size_t j = 0; j < L; ++j) {
            double* col = f.data();   // borrowed scratch, sized max(nn, nl)
            std::fill(col, col + L, 0.0);
            col[j] = 1.0;
            backSolve(gll, permL, nl, col);
            for (std::size_t i = 0; i < L; ++i) linv[i * L + j] = col[i];
        }
    }
    // R = Gll^-1 Gln, P = Gnl Gll^-1, S = Gnn - Gnl R
    for (std::size_t i = 0; i < L; ++i)
        for (std::size_t j = 0; j < K; ++j) {
            double t = 0.0;
            for (std::size_t k = 0; k < L; ++k) t += linv[i * L + k] * g[static_cast<std::size_t>(goneNodes[k]) * N + static_cast<std::size_t>(keptNodes[j])];
            r[i * K + j] = t;
        }
    for (std::size_t i = 0; i < K; ++i)
        for (std::size_t j = 0; j < L; ++j) {
            double t = 0.0;
            for (std::size_t k = 0; k < L; ++k) t += g[static_cast<std::size_t>(keptNodes[i]) * N + static_cast<std::size_t>(goneNodes[k])] * linv[k * L + j];
            p[i * L + j] = t;
        }
    for (std::size_t i = 0; i < K; ++i)
        for (std::size_t j = 0; j < K; ++j) {
            double t = g[static_cast<std::size_t>(keptNodes[i]) * N + static_cast<std::size_t>(keptNodes[j])];
            for (std::size_t k = 0; k < L; ++k) t -= g[static_cast<std::size_t>(keptNodes[i]) * N + static_cast<std::size_t>(goneNodes[k])] * r[k * K + j];
            s[i * K + j] = t;
        }
}

void Net::rightSide(bool dc, double scale)
{
    std::fill(b.begin(), b.end(), 0.0);
    auto volt = [&](int k) { return k == gnd ? 0.0 : scale * sourceV[static_cast<std::size_t>(-2 - k)]; };
    auto drive = [&](int pa, int pb, double c) {   // conductance c between pa and pb: a driven end feeds the other
        if (pa >= 0 && pb < 0) b[static_cast<std::size_t>(pa)] += c * volt(pb);
        if (pb >= 0 && pa < 0) b[static_cast<std::size_t>(pb)] += c * volt(pa);
    };
    for (const auto& e : resistors) drive(e.a, e.b, e.g);
    if (!dc)
        for (const auto& c : caps) {
            const double gc = c.g;
            drive(c.a, c.b, gc);
            const double hist = gc * c.vPrev + c.iPrev;   // the companion's source, from a to b
            if (c.a >= 0) b[static_cast<std::size_t>(c.a)] += hist;
            if (c.b >= 0) b[static_cast<std::size_t>(c.b)] -= hist;
        }
    for (const auto& l : neons) {
        const double c = l.on ? 1.0 / l.n.resistance : offLeak;
        drive(l.a, l.b, c);
        if (!l.on) continue;
        const double e = c * l.n.maintain;   // I(a to b) = c (Vab - maintain)
        if (l.a >= 0) b[static_cast<std::size_t>(l.a)] += e;
        if (l.b >= 0) b[static_cast<std::size_t>(l.b)] -= e;
    }
    const auto L = static_cast<std::size_t>(nl), K = static_cast<std::size_t>(nn);
    for (std::size_t i = 0; i < K; ++i) {
        double t = b[static_cast<std::size_t>(keptNodes[i])];
        for (std::size_t k = 0; k < L; ++k) t -= p[i * L + k] * b[static_cast<std::size_t>(goneNodes[k])];
        bn[i] = t;
    }
}

template <bool slopes> void Net::devices_(const double* v, double scale)
{
    const auto K = static_cast<std::size_t>(nn);
    std::fill(cur.begin(), cur.end(), 0.0);
    if (slopes) std::copy(s.begin(), s.end(), jac.begin());
    for (const auto& dev : devices) {
        std::visit(
            [&](const auto& t) {
                using T = std::decay_t<decltype(t)>;
                constexpr int M = T::pins - 1;
                int at[M + 1];
                double u[M];
                for (int m = 0; m <= M; ++m) {
                    const int q = dev.pins[static_cast<std::size_t>(m)];
                    at[m] = q >= 0 ? local[static_cast<std::size_t>(q)] : -1;   // the tubes' own nodes are all kept
                }
                auto volt = [&](int m) {
                    const int q = dev.pins[static_cast<std::size_t>(m)];
                    return q >= 0 ? v[at[m]] : q == gnd ? 0.0 : scale * sourceV[static_cast<std::size_t>(-2 - q)];
                };
                const double vk = volt(0);
                for (int m = 0; m < M; ++m) u[m] = volt(m + 1) - vk;
                double ii[M], dd[M * M];
                t.fast(u, dev.table, ii, dd);
                // pin j's current leaves its node; the cathode's is minus the rest
                double k = 0.0, dk[M] = {};
                for (int j = 0; j < M; ++j) {
                    k -= ii[j];
                    if constexpr (slopes)
                        for (int m = 0; m < M; ++m) dk[m] -= dd[j * M + m];
                    if (at[j + 1] < 0) continue;
                    const auto row = static_cast<std::size_t>(at[j + 1]);
                    cur[row] += ii[j];
                    if constexpr (slopes) {
                        double sum = 0.0;
                        for (int m = 0; m < M; ++m) {
                            if (at[m + 1] >= 0) jac[row * K + static_cast<std::size_t>(at[m + 1])] += dd[j * M + m];
                            sum += dd[j * M + m];
                        }
                        if (at[0] >= 0) jac[row * K + static_cast<std::size_t>(at[0])] -= sum;
                    }
                }
                if (at[0] >= 0) {
                    const auto row = static_cast<std::size_t>(at[0]);
                    cur[row] += k;
                    if constexpr (slopes) {
                        double sum = 0.0;
                        for (int m = 0; m < M; ++m) {
                            if (at[m + 1] >= 0) jac[row * K + static_cast<std::size_t>(at[m + 1])] += dk[m];
                            sum += dk[m];
                        }
                        jac[row * K + row] -= sum;
                    }
                }
            },
            dev.model);
    }
}

bool Net::newton(bool dc, double scale)
{
    const auto K = static_cast<std::size_t>(nn);
    const int limit = dc ? 200 : budget > 0 ? maxIterations : 8;
    bool fresh = dc || !haveLu;   // a Jacobian of this sample's own
    int chord = 0;
    for (iterations = 1; iterations <= limit; ++iterations) {
        if (fresh) {
            devices_<true>(vn.data(), scale);
            if (hold > 0.0)
                for (std::size_t i = 0; i < K; ++i) jac[i * K + i] += hold;
            haveLu = factor(jac, perm, nn);
            if (!haveLu) return false;
            chord = 0;
        } else {
            devices_<false>(vn.data(), scale);
        }
        for (std::size_t i = 0; i < K; ++i) {
            double t = cur[i] - bn[i];
            const double* row = &s[i * K];
            for (std::size_t j = 0; j < K; ++j) t += row[j] * vn[j];
            if (hold > 0.0) t += hold * (vn[i] - anchor[i]);
            f[i] = -t;
        }
        backSolve(jac, perm, nn, f.data());
        double moved = 0.0;
        for (std::size_t i = 0; i < K; ++i) moved = std::max(moved, std::fabs(f[i]));
        const double damp = moved > stepLimit ? stepLimit / moved : 1.0;   // a long step shortened whole: its direction kept
        for (std::size_t i = 0; i < K; ++i) vn[i] += damp * f[i];
        moved *= damp;
        if (!std::isfinite(moved)) return haveLu = false;
        if (moved < (dc ? tolerance : settled)) return true;
        fresh = dc || ++chord >= 2 || iterations >= 6;   // two chord steps that did not settle: a new Jacobian (every step, past six)
    }
    return false;
}

bool Net::continuation()
{
    // pseudo-transient continuation: one Newton step at a time on F(v) + hold (v - anchor) = 0,
    // the anchor following the solution; the tie loosened while the residual falls, tightened when
    // it grows, and dropped once it is small
    const auto K = static_cast<std::size_t>(nn);
    std::copy(x1.begin(), x1.end(), vn.begin());
    auto residual = [&] {
        devices_<false>(vn.data(), 1.0);
        double worst = 0.0;
        for (std::size_t i = 0; i < K; ++i) {
            double t = cur[i] - bn[i];
            const double* row = &s[i * K];
            for (std::size_t j = 0; j < K; ++j) t += row[j] * vn[j];
            worst = std::max(worst, std::fabs(t));
        }
        return worst;
    };
    double last = residual();
    hold = 1e-2;
    bool ok = false;
    for (int k = 0; k < 80 && !ok; ++k) {
        std::copy(vn.begin(), vn.end(), anchor.begin());
        devices_<true>(vn.data(), 1.0);
        for (std::size_t i = 0; i < K; ++i) jac[i * K + i] += hold;
        if (!factor(jac, perm, nn)) break;
        for (std::size_t i = 0; i < K; ++i) {
            double t = cur[i] - bn[i];
            const double* row = &s[i * K];
            for (std::size_t j = 0; j < K; ++j) t += row[j] * vn[j];
            f[i] = -t;
        }
        backSolve(jac, perm, nn, f.data());
        double big = 0.0;
        for (std::size_t i = 0; i < K; ++i) big = std::max(big, std::fabs(f[i]));
        const double damp = big > stepLimit ? stepLimit / big : 1.0;
        for (std::size_t i = 0; i < K; ++i) vn[i] += damp * f[i];
        const double now = residual();
        hold = now < last ? hold * 0.25 : hold * 4.0;
        last = now;
        if (hold < 1e-9) {   // loose enough: plain Newton finishes it
            hold = 0.0;
            haveLu = false;
            ok = newton(false, 1.0);
            if (!ok) hold = 1e-8;
        }
    }
    hold = 0.0;
    haveLu = false;
    return ok;
}

bool Net::prepare(double rate)
{
    n = static_cast<int>(names.size());
    dt = 1.0 / rate;
    local.assign(static_cast<std::size_t>(n), 0);
    std::vector<bool> kept(static_cast<std::size_t>(n), false);
    for (const auto& dev : devices)
        for (int m = 0; m < dev.count; ++m)
            if (dev.pins[static_cast<std::size_t>(m)] >= 0) kept[static_cast<std::size_t>(dev.pins[static_cast<std::size_t>(m)])] = true;
    keptNodes.clear(), goneNodes.clear();
    for (int i = 0; i < n; ++i) {
        if (kept[static_cast<std::size_t>(i)]) local[static_cast<std::size_t>(i)] = static_cast<int>(keptNodes.size()), keptNodes.push_back(i);
        else local[static_cast<std::size_t>(i)] = -1 - static_cast<int>(goneNodes.size()), goneNodes.push_back(i);
    }
    nn = static_cast<int>(keptNodes.size()), nl = static_cast<int>(goneNodes.size());
    const auto N = static_cast<std::size_t>(n), K = static_cast<std::size_t>(nn), L = static_cast<std::size_t>(nl);
    const std::size_t big = std::max(K, L);
    g.assign(N * N, 0.0);
    s.assign(K * K, 0.0), p.assign(K * L, 0.0), r.assign(L * K, 0.0), linv.assign(L * L, 0.0);
    b.assign(N, 0.0), bn.assign(K, 0.0);
    jac.assign(big * big, 0.0), f.assign(big, 0.0), cur.assign(K, 0.0);
    perm.assign(K, 0), permL.assign(L, 0);
    x.assign(N, 0.0), vn.assign(K, 0.0), x1 = x2 = anchor = vn;
    for (auto& l : neons) l.on = false;
    return operatingPoint();
}

void Net::recover()
{
    const auto L = static_cast<std::size_t>(nl), K = static_cast<std::size_t>(nn);
    for (std::size_t i = 0; i < K; ++i) x[static_cast<std::size_t>(keptNodes[i])] = vn[i];
    for (std::size_t i = 0; i < L; ++i) {
        double t = 0.0;
        for (std::size_t k = 0; k < L; ++k) t += linv[i * L + k] * b[static_cast<std::size_t>(goneNodes[k])];
        for (std::size_t k = 0; k < K; ++k) t -= r[i * K + k] * vn[k];
        x[static_cast<std::size_t>(goneNodes[i])] = t;
    }
}

bool Net::operatingPoint()
{
    reduce(true);
    std::fill(vn.begin(), vn.end(), 0.0);
    bool ok = true;
    for (int k = 1; k <= 10; ++k) {
        rightSide(true, k / 10.0);
        ok = newton(true, k / 10.0);
    }
    // the lamps: lit where the operating point puts them over their striking voltage
    recover();
    bool lit = false;
    for (auto& l : neons) lit |= (l.on = v(l.a) - v(l.b) > l.n.strike);
    if (lit) {
        reduce(true);
        rightSide(true, 1.0);
        ok = newton(true, 1.0);
        recover();
    }
    x1 = x2 = vn;
    for (auto& c : caps) c.vPrev = v(c.a) - v(c.b), c.iPrev = 0.0;
    dirty = true;
    return ok;
}

void Net::step()
{
    if (dirty) reduce(false), dirty = false;
    rightSide(false, 1.0);
    const auto K = static_cast<std::size_t>(nn);
    for (std::size_t i = 0; i < K; ++i) vn[i] = 2.0 * x1[i] - x2[i];   // a linear prediction
    bool jumped = false;
    if (!newton(false, 1.0)) {
        jumped = true;
        ++continued;
        if (budget <= 0 || (--budget, !continuation())) {
            ++failures;
            std::copy(x1.begin(), x1.end(), vn.begin());
        }
        haveLu = false;
    }
    totalIterations += iterations, ++totalSteps;
    // a node far past any supply: the solve has run away; back to the operating point
    if (!std::all_of(vn.begin(), vn.end(), [](double q) { return std::isfinite(q) && std::fabs(q) < 5000.0; })) {
        ++resets;
        if (budget > 0) {
            budget -= 4;
            operatingPoint();
        } else {
            vn = x1;   // the last good sample held until the next block's budget
        }
        return;
    }
    x2 = x1;
    x1 = vn;
    recover();
    for (auto& c : caps) {
        const double vab = v(c.a) - v(c.b);
        // after a jump, the capacitor's current as backward Euler has it: the trapezoidal rule
        // would ring on the step
        c.iPrev = jumped ? 0.5 * c.g * (vab - c.vPrev) : c.g * (vab - c.vPrev) - c.iPrev;
        c.vPrev = vab;
    }
    for (auto& l : neons) {
        const double vab = v(l.a) - v(l.b);
        if (!l.on && vab > l.n.strike) l.on = true, dirty = true;
        else if (l.on && (vab - l.n.maintain) / l.n.resistance < l.n.extinction) l.on = false, dirty = true;
    }
}

// ---------------------------------------------------------------------------------------------

std::string Net::spice(const std::vector<std::pair<std::string, std::string>>& replace) const
{
    std::string s;
    char b[256];
    for (std::size_t i = 0; i < sourceNames.size(); ++i) {
        std::string what;
        for (const auto& [name, text] : replace)
            if (name == sourceNames[i]) what = text;
        if (what.empty()) {
            std::snprintf(b, sizeof b, "DC %.10g", sourceV[i]);
            what = b;
        }
        s += "V_" + sourceNames[i] + " " + sourceNames[i] + " 0 " + what + "\n";
    }
    for (std::size_t i = 0; i < resistors.size(); ++i) {
        std::snprintf(b, sizeof b, "R%zu %s %s %.10g\n", i, nodeName(resistors[i].a).c_str(), nodeName(resistors[i].b).c_str(), resistors[i].value);
        s += b;
    }
    for (std::size_t i = 0; i < caps.size(); ++i) {
        if (caps[i].c <= 0.0) continue;
        std::snprintf(b, sizeof b, "C%zu %s %s %.10g\n", i, nodeName(caps[i].a).c_str(), nodeName(caps[i].b).c_str(), caps[i].c);
        s += b;
    }
    for (std::size_t i = 0; i < neons.size(); ++i) {
        const auto& l = neons[i];
        const double on = l.n.strike - l.n.maintain, off = l.n.extinction * l.n.resistance;
        std::snprintf(b, sizeof b,
                      "V_%s_m %s %s_x DC %.10g\nS_%s %s_x %s %s_x %s sw_%s\n.model sw_%s sw vt=%.10g vh=%.10g ron=%.10g roff=1e12\n",
                      l.name.c_str(), nodeName(l.a).c_str(), l.name.c_str(), l.n.maintain, l.name.c_str(), l.name.c_str(), nodeName(l.b).c_str(),
                      l.name.c_str(), nodeName(l.b).c_str(), l.name.c_str(), l.name.c_str(), (on + off) / 2, (on - off) / 2, l.n.resistance);
        s += b;
    }
    for (const auto& dev : devices) {
        const std::string k = nodeName(dev.pins[0]);
        std::visit(
            [&](const auto& t) {
                using T = std::decay_t<decltype(t)>;
                constexpr int M = T::pins - 1;
                Ex vv[M] = {}, ii[M] = {};
                for (int m = 0; m < M; ++m) vv[m] = Ex("V(" + nodeName(dev.pins[static_cast<std::size_t>(m + 1)]) + "," + k + ")");
                t.currents(vv, ii);
                for (int m = 0; m < M; ++m) {
                    if (ii[m].s.find("V(") == std::string::npos) continue;   // a pin that takes nothing (the deflectors)
                    s += "B_" + dev.name + "_" + std::to_string(m + 1) + " " + nodeName(dev.pins[static_cast<std::size_t>(m + 1)]) + " " + k + " I=" + ii[m].s + "\n";
                }
            },
            dev.model);
    }
    return s;
}

}  // namespace ms
