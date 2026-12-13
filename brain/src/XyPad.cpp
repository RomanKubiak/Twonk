#include "XyPad.hpp"

#include "Parameters.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <sstream>

XyPad::XyPad(Parameters& params)
    : params(params)
{
}

void XyPad::registerParams(Parameters& params)
{
    // the point: what the routes read
    params.add("xypad.x", "Pad X", ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, 0);
    params.add("xypad.y", "Pad Y", ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, 0);
    params.add("xypad.touch", "Pad Touch", ParamKind::real, 0, 1, 0.01f, 0.0f, ParamRole::none, 0);
    // how it behaves
    params.add("xypad.mode", "Pad Mode", ParamKind::option, 0, modeCount - 1, 1, hold, ParamRole::none, 0,
               {"HOLD", "SPRING", "BOUNCE", "KAOSS"});
    params.add("xypad.return", "Return", ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, 0);
    params.add("xypad.gravity", "Gravity", ParamKind::real, 0, 1, 0.01f, 0.0f, ParamRole::none, 0);
    params.add("xypad.bounce", "Bounce", ParamKind::real, 0, 1, 0.01f, 0.85f, ParamRole::none, 0);
    params.add("xypad.friction", "Friction", ParamKind::real, 0, 1, 0.01f, 0.1f, ParamRole::none, 0);
    params.add("xypad.fade", "Fade", ParamKind::real, 0, 1, 0.01f, 0.3f, ParamRole::none, 0);
    params.add("xypad.hold", "Hold", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, 0);
    // the take
    params.add("xypad.bars", "Bars", ParamKind::option, 0, 3, 1, 1, ParamRole::none, 0, {"1", "2", "4", "8"});
    params.add("xypad.play", "Play", ParamKind::boolean, 0, 1, 1, 1, ParamRole::none, 0);
    params.add("xypad.sync", "Sync", ParamKind::boolean, 0, 1, 1, 1, ParamRole::none, 0);
}

float XyPad::setting(const char* key, float fallback) const
{
    const Parameter* p = params.find(std::string("xypad.") + key);
    return p ? p->value() : fallback;
}

void XyPad::finger(bool isDown, float x, float y, int from)
{
    if (down && from != source && isDown) return;   // the other screen has it
    if (!down && !isDown) return;
    source = from;
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (isDown) {
        fx = std::clamp(x, 0.0f, 1.0f);
        fy = std::clamp(y, 0.0f, 1.0f);
        if (!down) { lastFx = fx; lastFy = fy; vx = vy = 0.0f; path.clear(); recent.clear(); }
        recent.push_back({t, fx, fy});
        if (recent.size() > 16) recent.erase(recent.begin());
    } else if (down) {
        // let go: thrown with the speed of its last 0.1 s (none if it stopped before lifting)
        vx = vy = 0.0f;
        for (const Sample& s : recent)
            if (t - s.t <= 0.12 && t - s.t > 0.02 && !recent.empty()) {
                const float span = static_cast<float>(recent.back().t - s.t);
                if (span > 0.01f) { vx = (recent.back().x - s.x) / span; vy = (recent.back().y - s.y) / span; }
                break;
            }
        recent.clear();
    }
    down = isDown;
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

void XyPad::update(double seconds, std::int64_t tick, bool playing, double bpm)
{
    if (!px) px = params.find("xypad.x");
    if (!py) py = params.find("xypad.y");
    if (!ptouch) ptouch = params.find("xypad.touch");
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

    // the finger, or what the point does without one
    if (down) {
        lastFx = fx;
        lastFy = fy;
        now.x = fx;
        now.y = fy;
        now.touch = 1.0f;
    } else {
        switch (mode) {
        case spring: {
            const float rate = 1.5f + 30.0f * setting("return", 0.5f);
            const float k = 1.0f - std::exp(-dt * rate);
            now.x += (0.5f - now.x) * k;
            now.y += (0.5f - now.y) * k;
            now.touch = 0.0f;
            break;
        }
        case bounce: {
            const float restitution = setting("bounce", 0.85f);
            vy -= 4.0f * setting("gravity", 0.0f) * dt;                       // pad heights a second, squared
            const float drag = std::exp(-dt * 4.0f * setting("friction", 0.1f));
            vx *= drag;
            vy *= drag;
            now.x += vx * dt;
            now.y += vy * dt;
            if (now.x < 0.0f) { now.x = -now.x; vx = -vx * restitution; }
            if (now.x > 1.0f) { now.x = 2.0f - now.x; vx = -vx * restitution; }
            if (now.y < 0.0f) { now.y = -now.y; vy = -vy * restitution; }
            if (now.y > 1.0f) { now.y = 2.0f - now.y; vy = -vy * restitution; }
            now.x = std::clamp(now.x, 0.0f, 1.0f);
            now.y = std::clamp(now.y, 0.0f, 1.0f);
            if (std::fabs(vx) < 1e-3f && std::fabs(vy) < 1e-3f && now.y <= 1e-3f) vx = vy = 0.0f;   // come to rest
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

    // the take: armed, it starts on the next bar (synced) or at once
    if (rec == Rec::armed) {
        const bool barCrossed = std::floor(beat / 4.0) != std::floor(lastBeat / 4.0) && beat > lastBeat;
        if (!sync || barCrossed) {
            rec = Rec::recording;
            recStart = sync ? std::floor(beat / 4.0) * 4.0 : beat;
            static const int barsOf[4] = {1, 2, 4, 8};
            const int bars = barsOf[std::clamp(static_cast<int>(setting("bars", 1.0f)), 0, 3)];
            take.assign(static_cast<std::size_t>(bars * 4 * pointsPerBeat), Point{});
            recFilled = -1;
        }
    }
    if (rec == Rec::recording) {
        const int at = static_cast<int>((beat - recStart) * pointsPerBeat);
        if (at < 0 || beat < lastBeat - 0.5) {   // the transport went back: start again on its next bar
            rec = Rec::armed;
        } else {
            for (int i = recFilled + 1; i <= at && i < static_cast<int>(take.size()); ++i)
                take[static_cast<std::size_t>(i)] = now;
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
        if (!down) {   // a finger overrides the take while it is down
            const double f = phase * pointsPerBeat;
            const std::size_t i = static_cast<std::size_t>(f) % take.size();
            const Point& a = take[i];
            const Point& b = take[(i + 1) % take.size()];
            const float t = static_cast<float>(f - std::floor(f));
            now.x = a.x + (b.x - a.x) * t;
            now.y = a.y + (b.y - a.y) * t;
            now.touch = a.touch + (b.touch - a.touch) * t;
            vx = vy = 0.0f;
        }
    }
    lastBeat = beat;

    if (down) {   // the trail: the finger's last half second or so
        path.push_back(now);
        if (path.size() > 24) path.erase(path.begin());
    } else if (!path.empty() && dt > 0.0f) {
        path.erase(path.begin());
    }
    write();
}

void XyPad::write()
{
    const auto put = [](Parameter* p, float v) {
        if (p && std::fabs(p->value() - v) > 1e-4f) p->set(v);
    };
    put(px, now.x);
    put(py, now.y);
    put(ptouch, now.touch);
}

std::string XyPad::capture() const
{
    if (take.empty()) return "";
    std::string out = "xyrec " + std::to_string(take.size() / pointsPerBeat);
    char number[48];
    std::snprintf(number, sizeof number, " %.4f", takeOffset);
    out += number;
    for (const Point& p : take) {
        std::snprintf(number, sizeof number, " %d,%d,%d", static_cast<int>(std::lround(p.x * 1000.0f)),
                      static_cast<int>(std::lround(p.y * 1000.0f)), static_cast<int>(std::lround(p.touch * 1000.0f)));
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
    std::vector<Point> points;
    points.reserve(static_cast<std::size_t>(beats * pointsPerBeat));
    std::string field;
    while (in >> field && static_cast<int>(points.size()) < beats * pointsPerBeat) {
        int x = 500, y = 500, t = 0;
        if (std::sscanf(field.c_str(), "%d,%d,%d", &x, &y, &t) != 3) break;
        points.push_back({std::clamp(x, 0, 1000) / 1000.0f, std::clamp(y, 0, 1000) / 1000.0f, std::clamp(t, 0, 1000) / 1000.0f});
    }
    if (static_cast<int>(points.size()) == beats * pointsPerBeat) {
        take = std::move(points);
        takeOffset = offset;
    }
    return true;
}
