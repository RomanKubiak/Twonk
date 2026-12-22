#include "MeshDrum.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr double twoPi = 6.283185307179586;

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

/// @brief tanh, near enough for the rim's allpass and much cheaper (within 2 % to |x| = 3, then 1).
double softTanh(double x)
{
    if (x > 3.0) return 1.0;
    if (x < -3.0) return -1.0;
    const double x2 = x * x;
    return x * (27.0 + x2) / (27.0 + 9.0 * x2);
}

/// @brief STK's bow table: the friction a bow at relative speed @p v puts on what it bows.
double bowTable(double v, double slope)
{
    const double f = std::pow(std::fabs(v * slope) + 0.75, -4.0);
    return std::clamp(f, 0.01, 1.0);
}

}  // namespace

MeshDrum::MeshDrum()
{
    std::copy(std::begin(defaults), std::end(defaults), c);
    lines.assign(static_cast<std::size_t>(junctions) * 4u * maxSegment, 0.0f);
    // the rim's ports: each junction on an edge, the side that faces out
    int p = 0;
    for (int k = 0; k < side; ++k) {
        rimJunction[p] = k, rimSide[p++] = 0;                          // the top row, north
        rimJunction[p] = (side - 1) * side + k, rimSide[p++] = 2;     // the bottom, south
        rimJunction[p] = k * side, rimSide[p++] = 3;                   // the left column, west
        rimJunction[p] = k * side + side - 1, rimSide[p++] = 1;       // the right, east
    }
}

void MeshDrum::prepare(unsigned int sampleRate)
{
    rate = std::max(8000u, sampleRate);
    silence();
}

void MeshDrum::set(int index, float value)
{
    if (index < 0 || index >= controlCount || !std::isfinite(value)) return;
    c[index] = value;
}

void MeshDrum::silence()
{
    for (Mode& m : modes) m.y1 = m.y2 = 0.0;
    std::fill(lines.begin(), lines.end(), 0.0f);
    for (Rim& r : rims) r = Rim{};
    bowLevel = bowTarget = 0.0;
    lastModes = lastMesh = 0.0;
    dc[0] = dc[1] = dcIn[0] = dcIn[1] = 0.0;
    age = 1e9;
    tension = 0.0;
    quiet = 0;
    ringing = false;
}

double MeshDrum::noise()
{
    dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
    return static_cast<double>(dice) / 2147483648.0 - 1.0;
}

void MeshDrum::strikeModes()
{
    const int b = std::clamp(static_cast<int>(std::lround(c[body])), 0, mesh::bodyCount - 1);
    const double stretch = 0.8 + 0.4 * clamp01(c[spread]);   // the ratios' exponent
    const double base = std::max(0.004, static_cast<double>(c[decay]));
    const double damping = 1.6 * clamp01(c[damp]);
    const double where = clamp01(c[position]);
    for (int k = 0; k < mesh::modeCount; ++k) {
        Mode& m = modes[k];
        m.ratio = std::pow(mesh::ratio(b, k), stretch);
        m.t60 = std::max(0.004, base * std::pow(m.ratio, -damping));
        m.weight = mesh::weight(k, where);
    }
}

void MeshDrum::tuneModes(double factor)
{
    for (Mode& m : modes) {
        const double f = f0 * m.ratio * factor;
        if (f >= 0.45 * rate || f < 10.0) {
            m.drive = 0.0;   // past the band: silent, its ringing let die
            m.b1 *= 0.5, m.b2 *= 0.5;
            continue;
        }
        const double theta = twoPi * f / rate;
        const double r = std::exp(-6.907755 / (m.t60 * rate));   // -60 dB in t60
        m.b1 = 2.0 * r * std::cos(theta);
        m.b2 = -r * r;
        m.drive = std::sin(theta) * m.weight;   // a unit of force: a sine of the weight's height
    }
}

void MeshDrum::hit(const cell::DrumHit& h)
{
    const double velocity = clamp01(h.level);
    kind = std::clamp(static_cast<int>(std::lround(c[exciter])), 0, exciterCount - 1);
    hard = clamp01(c[hardness] + 0.5 * h.cutoff + 0.25 * (velocity - 0.75));
    f0 = std::clamp(static_cast<double>(c[freq]), 10.0, 8000.0) * std::exp2((c[tune] + h.pitch) / 12.0);
    nonlinearNow = clamp01(c[nonlinear] + 0.5 * h.reso);
    strength = velocity;
    strikeModes();
    if (h.decay != 0.0f)
        for (Mode& m : modes) m.t60 *= std::exp2(2.0 * h.decay);
    // a hard hit stretches the head: its pitch starts above and falls back as it rings
    tension = clamp01(c[bend]) * velocity;
    tensionFall = std::exp(-1.0 / (0.25 * std::max(0.02, modes[0].t60) * rate));
    tuneModes(1.0 + 0.5 * tension);
    sinceRetune = 0;

    // the strike: a pulse, as long as the stick is soft
    static constexpr double widest[exciterCount] = {0.0012, 0.008, 0.012, 0.0, 0.0};
    static constexpr double narrowest[exciterCount] = {0.00015, 0.0015, 0.003, 0.0, 0.0};
    width = std::max(1.0, rate * (widest[kind] + (narrowest[kind] - widest[kind]) * hard));
    age = 0.0;
    brushLow = 0.0;

    // the bow: up over ATTACK, held for the gate
    const double rise = std::max(0.001, static_cast<double>(c[attack]));
    bowTarget = kind == bow ? velocity : 0.0;
    bowRise = 1.0 - std::exp(-1.0 / (rise * rate / 3.0));
    bowFall = 1.0 - std::exp(-1.0 / (0.06 * rate));
    bowMinimum = rise * rate;
    liftAt = 0.0;

    // the mesh: its segments, its rim; struck where the modes are, heard at two other places
    const int newSegment = 1 + static_cast<int>(std::lround(clamp01(c[meshSize]) * (maxSegment - 1)));
    if (newSegment != segment) {
        segment = newSegment;
        std::fill(lines.begin(), lines.end(), 0.0f);
        for (Rim& r : rims) r = Rim{};
        at = 0;
    }
    const int col = 3 - static_cast<int>(std::lround(clamp01(c[position]) * 3.0));
    strikeAt = 3 * side + col;
    pickLeft = 2 * side + 5;
    pickRight = 5 * side + 2;
    // a wave meets the rim about once a crossing (side x segment x sqrt 2 samples): the loss there
    // takes MESH DECAY to -60 dB
    const double crossing = side * segment * 1.41421356 / rate;
    rimLoss = std::pow(10.0, -3.0 * crossing / std::max(0.01, static_cast<double>(c[meshDecay])));
    rimLow = 1.0 - std::exp(-twoPi * std::clamp(static_cast<double>(c[meshTone]), 50.0, 0.45 * rate) / rate);
    quiet = 0;
    ringing = true;
}

void MeshDrum::release()
{
    // a bow lifted before it has swelled keeps on until it has (a short step's gate)
    if (kind == bow && age < bowMinimum) liftAt = bowMinimum;
    else bowTarget = 0.0;
}

double MeshDrum::exciterSample()
{
    double x = 0.0;
    switch (kind) {
    case stick:
        if (age < width) x = std::sin(M_PI * age / width) * (M_PI / (2.0 * width));   // unit area
        if (age < 0.003 * rate) x += 0.15 * hard * noise() * std::exp(-age / (0.0006 * rate)) / std::max(1.0, width * 0.25);
        break;
    case mallet:
    case hand:
        if (age < width) x = (1.0 - std::cos(twoPi * age / width)) / width;   // unit area
        if (kind == hand && age < 0.02 * rate) x += 0.02 * noise() * std::exp(-age / (0.004 * rate)) / std::max(1.0, width * 0.1);
        break;
    case brush: {
        const double rise = std::max(0.002, static_cast<double>(c[attack])) * rate;
        const double fall = (0.12 - 0.08 * hard) * rate;
        const double env = age < rise ? age / rise : std::exp(-(age - rise) / fall);
        if (age > rise + 8.0 * fall) break;
        const double a = 1.0 - std::exp(-twoPi * (1500.0 + 10500.0 * hard) / rate);
        brushLow += a * (noise() - brushLow);
        x = 0.06 * env * brushLow;
        break;
    }
    default: break;
    }
    age += 1.0;
    return x * strength;
}

double MeshDrum::meshStep(double in, double& right)
{
    // each junction: the waves come in from its four sides, it takes half their sum, and sends
    // back on each side that less what came in there. A side at the rim gets its own wave back,
    // through the rim: lowpassed, a little lost, its phase bent by the allpass, inverted. The
    // planes are whole rows of junctions, so the compiler can take them four at a time.
    const std::size_t plane = static_cast<std::size_t>(maxSegment) * junctions;
    const std::size_t slot = static_cast<std::size_t>(at) * junctions;
    const float* sent[4];
    float* write[4];
    for (int d = 0; d < 4; ++d) write[d] = lines.data() + static_cast<std::size_t>(d) * plane + slot, sent[d] = write[d];
    // from the north: what the junction above sent south; east: what the one right sent west...
    for (int j = side; j < junctions; ++j) incoming[0][j] = sent[2][j - side];
    for (int j = 0; j < junctions - side; ++j) incoming[2][j] = sent[0][j + side];
    for (int j = 0; j < junctions - 1; ++j) incoming[1][j] = sent[3][j + 1];
    for (int j = 1; j < junctions; ++j) incoming[3][j] = sent[1][j - 1];
    // the rim (overwriting the row ends the shifts above got wrong)
    const double bendBy = nonlinearNow * 0.95;
    const float loss = static_cast<float>(rimLoss);
    for (int p = 0; p < ports; ++p) {
        Rim& rim = rims[p];
        const int j = rimJunction[p], d = rimSide[p];
        rim.low += rimLow * (static_cast<double>(sent[d][j]) - rim.low);
        double y = rim.low;
        if (bendBy > 0.0) {   // a first-order allpass, its coefficient bent by its own last output
            const double k = bendBy * softTanh(6.0 * rim.y1);
            const double ap = k * y + rim.x1 - k * rim.y1;
            rim.x1 = y, rim.y1 = ap;
            y = ap;
        }
        incoming[d][j] = -loss * static_cast<float>(y);
    }
    for (int j = 0; j < junctions; ++j) node[j] = 0.5f * (incoming[0][j] + incoming[1][j] + incoming[2][j] + incoming[3][j]);
    node[strikeAt] += static_cast<float>(in);
    for (int d = 0; d < 4; ++d)
        for (int j = 0; j < junctions; ++j) write[d][j] = node[j] - incoming[d][j];
    at = at + 1 >= segment ? 0 : at + 1;
    right = node[pickRight];
    return node[pickLeft];
}

bool MeshDrum::render(float* left, float* right, unsigned int frames)
{
    if (!ringing) return false;
    const double mix = clamp01(c[meshMix]);
    const double gainOut = std::pow(clamp01(c[level]), 1.5) * 0.9;
    const double heat = 1.0 + 7.0 * clamp01(c[drive]);
    const double heatNorm = 1.0 / std::tanh(heat);
    const bool hot = c[drive] > 0.001f;
    const double modesToMesh = 0.5 * clamp01(c[toMesh]), meshToModes = 0.5 * clamp01(c[toModes]);
    const double slope = 5.0 - 4.0 * clamp01(c[pressure]);
    const double dcCoef = 1.0 - twoPi * 20.0 / rate;
    const bool meshOn = mix > 0.0 || modesToMesh > 0.0;
    double peak = 0.0;
    for (unsigned int i = 0; i < frames; ++i) {
        if (++sinceRetune >= retune && tension > 1e-4) {   // the head's tension, falling
            tension *= std::pow(tensionFall, retune);
            tuneModes(1.0 + 0.5 * tension);
            sinceRetune = 0;
        }
        double force = exciterSample();
        // the bow: its friction against how the modes move under it
        if (liftAt > 0.0 && age >= liftAt) bowTarget = 0.0, liftAt = 0.0;
        bowLevel += (bowTarget > bowLevel ? bowRise : bowFall) * (bowTarget - bowLevel);
        if (bowLevel > 1e-4) {
            const double speed = 0.3 * bowLevel - 0.05 * lastModes;
            force += 0.2 * speed * bowTable(speed, slope);
        }
        force += meshToModes * lastMesh;
        double sum = 0.0;
        for (Mode& m : modes) {
            const double y = m.b1 * m.y1 + m.b2 * m.y2 + m.drive * force;
            m.y2 = m.y1, m.y1 = y;
            sum += y;
        }
        lastModes = sum;
        double meshL = 0.0, meshR = 0.0;
        if (meshOn) {
            meshL = meshStep(4.0 * force + modesToMesh * sum, meshR);
            lastMesh = meshL;
        }
        const double body = 0.35 * sum;
        double l = (1.0 - mix) * body + mix * 3.0 * meshL;
        double r = (1.0 - mix) * body + mix * 3.0 * meshR;
        // the DC a strike leaves in the mesh, out
        dc[0] = l - dcIn[0] + dcCoef * dc[0], dcIn[0] = l, l = dc[0];
        dc[1] = r - dcIn[1] + dcCoef * dc[1], dcIn[1] = r, r = dc[1];
        if (hot) l = std::tanh(heat * l) * heatNorm, r = std::tanh(heat * r) * heatNorm;
        l *= gainOut, r *= gainOut;
        if (!std::isfinite(l) || !std::isfinite(r) || std::fabs(l) > 40.0 || std::fabs(r) > 40.0) {   // ran away: stopped
            silence();
            std::fill(left + i, left + frames, 0.0f);
            std::fill(right + i, right + frames, 0.0f);
            return i > 0;
        }
        left[i] = static_cast<float>(std::clamp(l, -4.0, 4.0));
        right[i] = static_cast<float>(std::clamp(r, -4.0, 4.0));
        peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
    }
    // rung out: still a twentieth of a second below -100 dB, nothing bowing or brushing it
    const bool exciting = bowLevel > 1e-4 || bowTarget > 0.0 || (kind == brush && age < rate * 2.0);
    if (peak < 1e-5 && !exciting) {
        quiet += frames;
        if (quiet > static_cast<unsigned int>(0.05 * rate)) {
            silence();
            return true;
        }
    } else {
        quiet = 0;
    }
    return true;
}
