#include "KeyArp.hpp"

#include "Theme.hpp"
#include "Widgets/Button.hpp"
#include "Widgets/Text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace {
std::vector<KeyArp*>& registry()
{
    static std::vector<KeyArp*> list;
    return list;
}
}  // namespace

const char* KeyArp::divisionName(int d)
{
    static constexpr const char* names[divisionCount] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
    return names[std::clamp(d, 0, divisionCount - 1)];
}

int KeyArp::divisionTicks(int d)
{
    constexpr int p = TransportLine::ppqn;
    static constexpr int ticks[divisionCount] = {p, p / 2, p / 3, p / 4, p / 6, p / 8};
    return ticks[std::clamp(d, 0, divisionCount - 1)];
}

const char* KeyArp::modeName(int m)
{
    static constexpr const char* names[modeCount] = {"UP", "DOWN", "UP-DN", "RANDOM", "PLAYED"};
    return names[std::clamp(m, 0, modeCount - 1)];
}

KeyArp::KeyArp(int t) : target(t) { registry().push_back(this); }

KeyArp::~KeyArp()
{
    auto& r = registry();
    r.erase(std::remove(r.begin(), r.end(), this), r.end());
}

KeyArp& KeyArp::of(int t)
{
    static std::array<std::unique_ptr<KeyArp>, 64> engines;
    const std::size_t k = static_cast<std::size_t>(std::clamp(t, 0, 63));
    if (!engines[k]) engines[k] = std::make_unique<KeyArp>(static_cast<int>(k));
    return *engines[k];
}

const std::vector<KeyArp*>& KeyArp::all() { return registry(); }

void KeyArp::input(const std::bitset<128>& down)
{
    const std::bitset<128> pressed = down & ~lastDown;
    if (!takes()) {   // off: nothing kept over
        order.clear();
        lastDown = down;
        return;
    }
    if (hold) {
        // LATCH: a key touched goes into the sequence, touched again comes out of it
        for (int n = 0; n < 128; ++n) {
            if (!pressed.test(static_cast<std::size_t>(n))) continue;
            const auto it = std::find(order.begin(), order.end(), n);
            if (it == order.end()) order.push_back(n);
            else order.erase(it);
        }
    } else {
        // the keys held on the screen, in the order they went down
        order.erase(std::remove_if(order.begin(), order.end(), [&](int n) { return !down.test(static_cast<std::size_t>(n)); }), order.end());
        for (int n = 0; n < 128; ++n)
            if (down.test(static_cast<std::size_t>(n)) && std::find(order.begin(), order.end(), n) == order.end())
                order.push_back(n);
    }
    lastDown = down;
}

std::bitset<128> KeyArp::lit() const
{
    std::bitset<128> b = sounding;
    if (takes())
        for (const int n : order) b.set(static_cast<std::size_t>(n));
    return b;
}

std::vector<int> KeyArp::sequence() const
{
    std::vector<int> base = order;
    if (mode != played) std::sort(base.begin(), base.end());
    std::vector<int> seq;
    for (int o = 0; o < std::clamp(octaves, 1, 4); ++o)
        for (const int n : base)
            if (n + 12 * o < 128) seq.push_back(n + 12 * o);
    if (mode == down) std::reverse(seq.begin(), seq.end());
    return seq;
}

int KeyArp::nextNote(const std::vector<int>& seq)
{
    const int count = static_cast<int>(seq.size());
    if (mode == random) {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        return seq[seed % static_cast<std::uint32_t>(count)];
    }
    if (mode == upDown && count > 1) {
        if (position >= count) position = count - 1;
        const int n = seq[static_cast<std::size_t>(position)];
        if (position + direction < 0 || position + direction >= count) direction = -direction;
        position += direction;
        return n;
    }
    if (position >= count) position = 0;
    return seq[static_cast<std::size_t>(position++)];
}

void KeyArp::pump(Out& out, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line)
{
    // the note-offs whose frame has gone by: no longer sounding
    offs.erase(std::remove_if(offs.begin(), offs.end(), [&](const Pending& p) {
                   if (p.frame > now) return false;
                   sounding.reset(static_cast<std::size_t>(p.note));
                   return true;
               }), offs.end());

    if (!on) {
        nextFrame = -1;
        // HOLD alone (or nothing): what sounds is what is held
        std::bitset<128> want;
        if (hold) for (const int n : order) want.set(static_cast<std::size_t>(n));
        for (int n = 0; n < 128; ++n) {
            const std::size_t k = static_cast<std::size_t>(n);
            if (sounding.test(k) && !want.test(k)) { out.off(*this, n, 0); sounding.reset(k); }
        }
        for (const int n : order)
            if (want.test(static_cast<std::size_t>(n)) && !sounding.test(static_cast<std::size_t>(n))) {
                out.on(*this, n, velocity, 0);
                sounding.set(static_cast<std::size_t>(n));
            }
        return;
    }

    const std::vector<int> seq = sequence();
    if (seq.empty()) {
        nextFrame = -1;
        position = 0;
        direction = 1;
        return;
    }
    const bool ticks = sync && line.running;
    if (nextFrame < 0 || ticks != onTicks) {   // a start: on the next division (SYNC), or now
        onTicks = ticks;
        if (ticks) {
            const int tps = std::max(1, divisionTicks(division));
            nextTick = static_cast<std::int64_t>(std::ceil(line.tickAt(now) / tps)) * tps;
            nextFrame = static_cast<std::int64_t>(std::llround(line.frameAt(static_cast<double>(nextTick))));
        } else if (nextFrame < now) {
            nextFrame = now;
        }
    }
    if (nextFrame < now - static_cast<std::int64_t>(0.05 * line.rate)) nextFrame = now;   // after a stall
    while (nextFrame <= horizon) {
        double stepFrames;
        if (sync) {
            const int tps = std::max(1, divisionTicks(division));
            stepFrames = static_cast<double>(tps) / std::max(1e-9, line.ticksPerFrame());
        } else {
            stepFrames = line.rate / static_cast<double>(rates[std::clamp(rate, 0, rateCount - 1)]);
        }
        const int note = nextNote(seq);
        const std::uint64_t at = static_cast<std::uint64_t>(std::max<std::int64_t>(1, nextFrame));
        const std::int64_t end = nextFrame + std::max<std::int64_t>(1, static_cast<std::int64_t>(stepFrames * std::clamp(gate, 0.05f, 0.95f)));
        out.on(*this, note, velocity, at);
        out.off(*this, note, static_cast<std::uint64_t>(end));
        sounding.set(static_cast<std::size_t>(note));
        offs.push_back({note, end});
        if (onTicks) {
            nextTick += std::max(1, divisionTicks(division));
            nextFrame = static_cast<std::int64_t>(std::llround(line.frameAt(static_cast<double>(nextTick))));
        } else {
            nextFrame += static_cast<std::int64_t>(std::llround(stepFrames));
        }
    }
}

void KeyArp::silence(Out& out)
{
    for (int n = 0; n < 128; ++n)
        if (sounding.test(static_cast<std::size_t>(n))) out.off(*this, n, 0);
    sounding.reset();
    offs.clear();
    order.clear();
    nextFrame = -1;
}

namespace widgets {

float arpStripHeight() { return Theme::px(34.0f); }

void arpStrip(const char* id, ImVec2 pos, ImVec2 size, KeyArp& arp)
{
    ImGui::PushID(id);
    const float gap = Theme::px(4.0f);
    // on a light bed of its own, readable on any panel
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(pos.x - Theme::px(3.0f), pos.y - Theme::px(3.0f)),
                                              ImVec2(pos.x + size.x + Theme::px(3.0f), pos.y + size.y + Theme::px(3.0f)), Theme::background(), Theme::px(7.0f));
    // ARP HOLD SYNC  -  rate  +  MODE OCT
    const float weights[8] = {1.0f, 1.0f, 1.0f, 0.55f, 1.0f, 0.55f, 1.2f, 1.0f};
    float total = 0.0f;
    for (const float w : weights) total += w;
    const float unit = (size.x - gap * 7.0f) / total;
    float x = pos.x;
    int cell = 0;
    const auto next = [&]() {
        const ImVec2 at(x, pos.y), sz(unit * weights[cell], size.y);
        ImGui::SetCursorScreenPos(at);
        x += sz.x + gap;
        ++cell;
        return sz;
    };
    if (button("arp", "ARP", next(), arp.on)) arp.on = !arp.on;
    if (button("hold", "LATCH", next(), arp.hold)) arp.hold = !arp.hold;
    if (button("sync", arp.sync ? "SYNC" : "FREE", next(), arp.sync)) arp.sync = !arp.sync;
    if (button("slower", "-", next())) {
        if (arp.sync) arp.division = std::max(0, arp.division - 1);
        else arp.rate = std::max(0, arp.rate - 1);
    }
    {
        char t[16];
        if (arp.sync) std::snprintf(t, sizeof t, "%s", KeyArp::divisionName(arp.division));
        else std::snprintf(t, sizeof t, "%g Hz", static_cast<double>(KeyArp::rates[std::clamp(arp.rate, 0, KeyArp::rateCount - 1)]));
        const ImVec2 sz = next();
        const ImVec2 at(x - gap - sz.x, pos.y);
        ImGui::GetWindowDrawList()->AddRect(at, ImVec2(at.x + sz.x, at.y + sz.y), Theme::ink(Theme::outlineAlpha), Theme::px(5.0f), Theme::px(1.5f));
        textCentered(at, ImVec2(at.x + sz.x, at.y + sz.y), t, Theme::px(15.0f), Theme::ink(Theme::textAlpha));
    }
    if (button("faster", "+", next())) {
        if (arp.sync) arp.division = std::min(KeyArp::divisionCount - 1, arp.division + 1);
        else arp.rate = std::min(KeyArp::rateCount - 1, arp.rate + 1);
    }
    if (button("mode", KeyArp::modeName(arp.mode), next(), false)) arp.mode = (arp.mode + 1) % KeyArp::modeCount;
    char oct[12];
    std::snprintf(oct, sizeof oct, "OCT %d", std::clamp(arp.octaves, 1, 4));
    if (button("oct", oct, next(), false)) arp.octaves = arp.octaves % 4 + 1;
    ImGui::PopID();
}

KeyboardResult arpKeyboard(const char* id, ImVec2 pos, ImVec2 size, Keyboard& kb, std::bitset<128> lit, KeyArp& arp)
{
    const float strip = arpStripHeight(), gap = Theme::px(4.0f);
    ImGui::PushID(id);
    arpStrip("arp", pos, ImVec2(size.x, strip), arp);
    ImGui::PopID();
    lit |= arp.lit();
    // while the arp has the keys, every finger on them counts (the screen takes ten)
    const bool chord = kb.chord;
    if (arp.takes()) kb.chord = true;
    const KeyboardResult r = keyboard(id, ImVec2(pos.x, pos.y + strip + gap), ImVec2(size.x, size.y - strip - gap), kb, lit);
    kb.chord = chord;
    arp.input(r.held);
    return r;
}

}  // namespace widgets
