#include "XyPad.hpp"

#include "CORE/Parameters.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <sstream>

/// @file XyPad.cpp
/// @brief The points' physics, and the take.

namespace {
constexpr float turnRadius = 0.08f;   ///< the hexagon's, for the walls: rolling a pad's width turns it about twice
constexpr float twoPi = 6.2831853f;

float wrapTurn(float t)
{
    t -= std::floor(t);
    return t >= 1.0f ? 0.0f : t;
}
/// @brief From turn @p a to turn @p b the short way round, -0.5..0.5.
float turnTo(float a, float b) { return b - a - std::round(b - a); }
}  // namespace

XyPad::XyPad(Parameters& params)
    : params(params)
{
}

void XyPad::registerParams(Parameters& params)
{
    // the points: what the routes read
    for (int p = 0; p < points; ++p) {
        const std::string n = std::to_string(p + 1);
        params.add(pointId(p, "x"), "Pad X" + n, ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, 0);
        params.add(pointId(p, "y"), "Pad Y" + n, ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, 0);
        params.add(pointId(p, "touch"), "Pad Touch" + n, ParamKind::real, 0, 1, 0.01f, 0.0f, ParamRole::none, 0);
        params.add(pointId(p, "turn"), "Pad Turn" + n, ParamKind::real, 0, 1, 0.01f, 0.0f, ParamRole::none, 0);
    }
    // how it behaves
    params.add("xypad.mode", "Pad Mode", ParamKind::option, 0, modeCount - 1, 1, hold, ParamRole::none, 0,
               {"HOLD", "SPRING", "BOUNCE", "KAOSS"});
    params.add("xypad.return", "Return", ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, 0);
    params.add("xypad.gravity", "Gravity", ParamKind::real, 0, 1, 0.01f, 0.0f, ParamRole::none, 0);
    params.add("xypad.bounce", "Bounce", ParamKind::real, 0, 1, 0.01f, 0.85f, ParamRole::none, 0);
    params.add("xypad.friction", "Friction", ParamKind::real, 0, 1, 0.01f, 0.1f, ParamRole::none, 0);
    params.add("xypad.spin", "Spin", ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, 0);
    params.add("xypad.fade", "Fade", ParamKind::real, 0, 1, 0.01f, 0.3f, ParamRole::none, 0);
    params.add("xypad.hold", "Hold", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, 0);
    // the take
    params.add("xypad.bars", "Bars", ParamKind::option, 0, 3, 1, 1, ParamRole::none, 0, {"1", "2", "4", "8"});
    params.add("xypad.play", "Play", ParamKind::boolean, 0, 1, 1, 1, ParamRole::none, 0);
    params.add("xypad.sync", "Sync", ParamKind::boolean, 0, 1, 1, 1, ParamRole::none, 0);
}

const XyPad::Ball& XyPad::ball(int which) const { return balls[static_cast<std::size_t>(std::clamp(which, 0, points - 1))]; }

float XyPad::setting(const char* key, float fallback) const
{
    const Parameter* p = params.find(std::string("xypad.") + key);
    return p ? p->value() : fallback;
}

void XyPad::finger(int which, bool isDown, float x, float y, int from)
{
    if (which < 0 || which >= points) return;
    Ball& b = balls[static_cast<std::size_t>(which)];
    if (b.down && from != b.source && isDown) return;   // another screen has it
    if (!b.down && !isDown) return;
    b.source = from;
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (isDown) {
        b.fx = std::clamp(x, 0.0f, 1.0f);
        b.fy = std::clamp(y, 0.0f, 1.0f);
        if (!b.down) {   // caught: it stops, turning too
            b.vx = b.vy = b.spin = 0.0f;
            b.path.clear();
            b.recent.clear();
            b.ax = b.fx;
            b.ay = b.fy;
            b.headed = false;
        }
        b.used = true;
        b.recent.push_back({t, b.fx, b.fy});
        if (b.recent.size() > 16) b.recent.erase(b.recent.begin());
    } else if (b.down) {
        // let go: thrown with the speed of its last 0.1 s (none if it stopped before lifting)
        b.vx = b.vy = 0.0f;
        for (const Sample& s : b.recent)
            if (t - s.t <= 0.12 && t - s.t > 0.02) {
                const float span = static_cast<float>(b.recent.back().t - s.t);
                if (span > 0.01f) { b.vx = (b.recent.back().x - s.x) / span; b.vy = (b.recent.back().y - s.y) / span; }
                break;
            }
        b.recent.clear();
    }
    b.down = isDown;
}

bool XyPad::moving() const
{
    if (!take.empty() && setting("play", 1.0f) > 0.5f) return true;
    const int mode = std::clamp(static_cast<int>(setting("mode", 0.0f)), 0, modeCount - 1);
    for (const Ball& b : balls) {
        if (b.down) return true;
        if (mode == bounce && (std::fabs(b.vx) > 1e-3f || std::fabs(b.vy) > 1e-3f || b.now.y > 1e-3f) && setting("gravity", 0.0f) > 0.0f) return true;
        if (mode == bounce && (std::fabs(b.vx) > 1e-3f || std::fabs(b.vy) > 1e-3f || std::fabs(b.spin) > 1e-3f)) return true;
        if (mode == spring && (std::fabs(b.now.x - 0.5f) > 1e-3f || std::fabs(b.now.y - 0.5f) > 1e-3f || std::fabs(turnTo(0.0f, b.now.turn)) > 1e-3f)) return true;
        if (mode == kaoss && b.now.touch > 0.0f && b.now.touch < 1.0f) return true;
    }
    return false;
}

void XyPad::record()
{
    if (rec != Rec::idle) {   // stop: a take cut short keeps its whole beats
        if (rec == Rec::recording) {
            const int beats = std::max(1, (recFilled + 1) / pointsPerBeat);
            take.resize(static_cast<std::size_t>(beats * pointsPerBeat));
            takeOffset = std::fmod(recStart, static_cast<double>(beats));
            if (Parameter* play = params.find("xypad.play")) play->set(1.0f);
        }
        rec = Rec::idle;
        return;
    }
    rec = Rec::armed;
}

void XyPad::clearTake()
{
    take.clear();
    if (rec == Rec::recording) rec = Rec::idle;
    position = 0.0f;
}

void XyPad::circle(Ball& b, float dt)
{
    // which way the finger goes, taken every little way: what that has turned by turns the point.
    // Straight on it does not turn; there and back again is no circle either.
    float turned = 0.0f;
    const float dx = b.fx - b.ax, dy = b.fy - b.ay;
    if (dx * dx + dy * dy >= 0.015f * 0.015f) {
        const float heading = std::atan2(dy, dx);
        if (b.headed) {
            const float by = turnTo(b.heading / twoPi, heading / twoPi);
            if (std::fabs(by) < 0.3f) turned = -by;   // y is up: clockwise is the heading falling
        }
        b.heading = heading;
        b.headed = true;
        b.ax = b.fx;
        b.ay = b.fy;
    }
    b.now.turn = wrapTurn(b.now.turn + turned);
    if (dt > 0.0f) b.spin += (turned / dt - b.spin) * (1.0f - std::exp(-dt * 8.0f));   // what it is let go with
}

void XyPad::move(Ball& b, int mode, float dt)
{
    if (b.down) {
        b.now = {b.fx, b.fy, 1.0f, b.now.turn};
        circle(b, dt);
        return;
    }
    Point& now = b.now;
    if (mode != bounce) b.spin = 0.0f;   // only a ball flying spins on
    switch (mode) {
    case spring: {
        const float rate = 1.5f + 30.0f * setting("return", 0.5f);
        const float k = 1.0f - std::exp(-dt * rate);
        now.x += (0.5f - now.x) * k;
        now.y += (0.5f - now.y) * k;
        now.turn = wrapTurn(now.turn + turnTo(now.turn, 0.0f) * k);   // upright again, the short way
        now.touch = 0.0f;
        break;
    }
    case bounce: {
        const float restitution = setting("bounce", 0.85f);
        b.vy -= 4.0f * setting("gravity", 0.0f) * dt;                       // pad heights a second, squared
        const float drag = std::exp(-dt * 4.0f * setting("friction", 0.1f));
        b.vx *= drag;
        b.vy *= drag;
        b.spin *= drag;
        now.x += b.vx * dt;
        now.y += b.vy * dt;
        // a wall grips it: towards the turning of a wheel rolling along that wall at its speed
        const float grip = setting("spin", 0.5f);
        const auto roll = [&](float along) { b.spin += (along / (twoPi * turnRadius) - b.spin) * grip; };
        if (now.x < 0.0f) { now.x = -now.x; b.vx = -b.vx * restitution; roll(-b.vy); }
        if (now.x > 1.0f) { now.x = 2.0f - now.x; b.vx = -b.vx * restitution; roll(b.vy); }
        if (now.y < 0.0f) { now.y = -now.y; b.vy = -b.vy * restitution; roll(b.vx); }
        if (now.y > 1.0f) { now.y = 2.0f - now.y; b.vy = -b.vy * restitution; roll(-b.vx); }
        now.turn = wrapTurn(now.turn + b.spin * dt);
        now.x = std::clamp(now.x, 0.0f, 1.0f);
        now.y = std::clamp(now.y, 0.0f, 1.0f);
        if (std::fabs(b.vx) < 1e-3f && std::fabs(b.vy) < 1e-3f && now.y <= 1e-3f && setting("gravity", 0.0f) > 0.0f) b.vx = b.vy = b.spin = 0.0f;   // come to rest on the floor
        now.touch = 0.0f;
        break;
    }
    case kaoss: {
        if (setting("hold", 0.0f) > 0.5f) { now.touch = 1.0f; break; }
        const float fade = 0.02f + 2.0f * setting("fade", 0.3f);   // seconds to fade out
        now.touch = std::max(0.0f, now.touch - dt / fade);
        break;
    }
    default:
        now.touch = 0.0f;
        break;
    }
}

void XyPad::update(double seconds, std::int64_t tick, bool playing, double bpm)
{
    for (int p = 0; p < points; ++p) {
        Ball& b = balls[static_cast<std::size_t>(p)];
        if (!b.px) b.px = params.find(pointId(p, "x"));
        if (!b.py) b.py = params.find(pointId(p, "y"));
        if (!b.ptouch) b.ptouch = params.find(pointId(p, "touch"));
        if (!b.pturn) b.pturn = params.find(pointId(p, "turn"));
    }
    const float dt = last < 0.0 ? 0.0f : static_cast<float>(std::clamp(seconds - last, 0.0, 0.1));
    last = seconds;
    const int mode = std::clamp(static_cast<int>(setting("mode", 0.0f)), 0, modeCount - 1);

    // the beat: the transport's, between its ticks by the clock; or one of its own
    const double perSecond = std::max(20.0, bpm) / 60.0;
    ownBeat += dt * perSecond;
    const bool sync = setting("sync", 1.0f) > 0.5f && playing;
    double beat = ownBeat;
    if (playing) {
        if (tick != lastTick) { lastTick = tick; tickTime = seconds; }
        beat = static_cast<double>(tick) / 24.0 + std::min((seconds - tickTime) * perSecond, 1.0 / 24.0 - 1e-6);
    } else {
        lastTick = -1;
    }
    if (!sync) beat = ownBeat;

    // the fingers, or what the points do without them
    for (Ball& b : balls) move(b, mode, dt);
    Frame frame;
    for (int p = 0; p < points; ++p) frame[static_cast<std::size_t>(p)] = balls[static_cast<std::size_t>(p)].now;

    // the take: armed, it starts on the next bar (synced) or at once
    if (rec == Rec::armed) {
        const bool barCrossed = std::floor(beat / 4.0) != std::floor(lastBeat / 4.0) && beat > lastBeat;
        if (!sync || barCrossed) {
            rec = Rec::recording;
            recStart = sync ? std::floor(beat / 4.0) * 4.0 : beat;
            static const int barsOf[4] = {1, 2, 4, 8};
            const int bars = barsOf[std::clamp(static_cast<int>(setting("bars", 1.0f)), 0, 3)];
            take.assign(static_cast<std::size_t>(bars * 4 * pointsPerBeat), Frame{});
            recFilled = -1;
        }
    }
    if (rec == Rec::recording) {
        const int at = static_cast<int>((beat - recStart) * pointsPerBeat);
        if (at < 0 || beat < lastBeat - 0.5) {   // the transport went back: start again on its next bar
            rec = Rec::armed;
        } else {
            for (int i = recFilled + 1; i <= at && i < static_cast<int>(take.size()); ++i)
                take[static_cast<std::size_t>(i)] = frame;
            recFilled = std::max(recFilled, std::min(at, static_cast<int>(take.size()) - 1));
            position = static_cast<float>(recFilled + 1) / static_cast<float>(take.size());
            if (at >= static_cast<int>(take.size())) {   // done: it plays from here on
                rec = Rec::idle;
                takeOffset = std::fmod(recStart, static_cast<double>(take.size()) / pointsPerBeat);
                if (Parameter* play = params.find("xypad.play")) play->set(1.0f);
            }
        }
    } else if (!take.empty() && setting("play", 1.0f) > 0.5f) {
        const double length = static_cast<double>(take.size()) / pointsPerBeat;
        double phase = std::fmod(beat - takeOffset, length);
        if (phase < 0.0) phase += length;
        position = static_cast<float>(phase / length);
        const double f = phase * pointsPerBeat;
        const std::size_t i = static_cast<std::size_t>(f) % take.size();
        const float t = static_cast<float>(f - std::floor(f));
        for (int p = 0; p < points; ++p) {
            Ball& b = balls[static_cast<std::size_t>(p)];
            if (b.down) continue;   // a finger overrides its point of the take while it is down
            const Point& a = take[i][static_cast<std::size_t>(p)];
            const Point& c = take[(i + 1) % take.size()][static_cast<std::size_t>(p)];
            b.now = {a.x + (c.x - a.x) * t, a.y + (c.y - a.y) * t, a.touch + (c.touch - a.touch) * t,
                     wrapTurn(a.turn + turnTo(a.turn, c.turn) * t)};
            if (b.now.touch > 0.0f || std::fabs(b.now.x - 0.5f) > 1e-3f || std::fabs(b.now.y - 0.5f) > 1e-3f) b.used = true;
            b.vx = b.vy = b.spin = 0.0f;
        }
    }
    lastBeat = beat;

    for (Ball& b : balls) {
        if (b.down) {   // the trail: the finger's last half second or so
            b.path.push_back(b.now);
            if (b.path.size() > 24) b.path.erase(b.path.begin());
        } else if (!b.path.empty() && dt > 0.0f) {
            b.path.erase(b.path.begin());
        }
    }
    write();
}

void XyPad::write()
{
    const auto put = [](Parameter* p, float v) {
        if (p && std::fabs(p->value() - v) > 1e-4f) p->set(v);
    };
    for (Ball& b : balls) {
        put(b.px, b.now.x);
        put(b.py, b.now.y);
        put(b.ptouch, b.now.touch);
        put(b.pturn, b.now.turn);
    }
}

std::string XyPad::capture() const
{
    if (take.empty()) return "";
    std::string out = "xyrec " + std::to_string(take.size() / pointsPerBeat);
    char number[160];
    std::snprintf(number, sizeof number, " %.4f", takeOffset);
    out += number;
    // a frame a field: the first point, and the others only when they were played; then, when
    // any turned, "@" and the three turns
    bool others = false, turns = false;
    for (const Frame& f : take)
        for (const Point& p : f) turns = turns || p.turn > 0.0f;
    for (const Frame& f : take)
        for (int p = 1; p < points; ++p)
            others = others || f[static_cast<std::size_t>(p)].touch > 0.0f || std::fabs(f[static_cast<std::size_t>(p)].x - 0.5f) > 1e-3f ||
                     std::fabs(f[static_cast<std::size_t>(p)].y - 0.5f) > 1e-3f;
    const auto milli = [](float v) { return static_cast<int>(std::lround(v * 1000.0f)); };
    for (const Frame& f : take) {
        int n = std::snprintf(number, sizeof number, " %d,%d,%d", milli(f[0].x), milli(f[0].y), milli(f[0].touch));
        for (int p = 1; others && p < points; ++p)
            n += std::snprintf(number + n, sizeof number - static_cast<std::size_t>(n), ",%d,%d,%d", milli(f[static_cast<std::size_t>(p)].x),
                               milli(f[static_cast<std::size_t>(p)].y), milli(f[static_cast<std::size_t>(p)].touch));
        if (turns)
            std::snprintf(number + n, sizeof number - static_cast<std::size_t>(n), "@%d,%d,%d", milli(f[0].turn), milli(f[1].turn), milli(f[2].turn));
        out += number;
    }
    return out + "\n";
}

bool XyPad::apply(const std::string& line)
{
    if (line.rfind("xyrec ", 0) != 0) return false;
    std::istringstream in(line.substr(6));
    int beats = 0;
    double offset = 0.0;
    if (!(in >> beats >> offset) || beats < 1 || beats > maxBars * 4) return true;
    std::vector<Frame> frames;
    frames.reserve(static_cast<std::size_t>(beats * pointsPerBeat));
    std::string field;
    while (in >> field && static_cast<int>(frames.size()) < beats * pointsPerBeat) {
        int v[3 * points] = {500, 500, 0, 500, 500, 0, 500, 500, 0};
        const int got = std::sscanf(field.c_str(), "%d,%d,%d,%d,%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8]);
        if (got < 3) break;
        int turn[points] = {0, 0, 0};   // none in a session from before the points turned
        if (const std::size_t at = field.find('@'); at != std::string::npos) std::sscanf(field.c_str() + at, "@%d,%d,%d", &turn[0], &turn[1], &turn[2]);
        Frame f;
        for (int p = 0; p < points; ++p)
            f[static_cast<std::size_t>(p)] = {std::clamp(v[3 * p], 0, 1000) / 1000.0f, std::clamp(v[3 * p + 1], 0, 1000) / 1000.0f,
                                              std::clamp(v[3 * p + 2], 0, 1000) / 1000.0f, wrapTurn(static_cast<float>(turn[p]) / 1000.0f)};
        frames.push_back(f);
    }
    if (static_cast<int>(frames.size()) == beats * pointsPerBeat) {
        take = std::move(frames);
        takeOffset = offset;
    }
    return true;
}
