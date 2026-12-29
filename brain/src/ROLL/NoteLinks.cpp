#include "NoteLinks.hpp"

#include "CORE/Parameters.hpp"

#include <algorithm>
#include <cmath>

/// @file NoteLinks.cpp
/// @brief Parameters taken by notes and given back.

void NoteLinks::hold(std::uint64_t key, const std::string& param, float value, std::uint64_t frame) { due.push_back({frame, key, param, value, true}); }

void NoteLinks::letGo(std::uint64_t key, std::uint64_t frame)
{
    if (frame == 0) {
        due.erase(std::remove_if(due.begin(), due.end(), [&](const Due& d) { return d.key == key; }), due.end());
        give(key);
        return;
    }
    due.push_back({frame, key, {}, 0.0f, false});
}

void NoteLinks::take(const Due& d)
{
    Parameter* p = params.find(d.param);
    if (!p) return;
    auto h = std::find_if(held.begin(), held.end(), [&](const Held& x) { return x.param == d.param; });
    if (h == held.end()) held.push_back({d.param, p->value(), 0.0f, {}}), h = held.end() - 1;
    else if (p->value() != h->wrote) h->was = p->value();   // turned by hand: that is where it stands now
    h->claims.push_back({d.key, d.value});
    p->setNormalized(d.value);
    h->wrote = p->value();
}

void NoteLinks::give(std::uint64_t key)
{
    for (std::size_t i = 0; i < held.size();) {
        Held& h = held[i];
        const auto c = std::find_if(h.claims.begin(), h.claims.end(), [&](const Claim& x) { return x.key == key; });
        if (c == h.claims.end()) { ++i; continue; }
        const bool last = c + 1 == h.claims.end();
        h.claims.erase(c);
        Parameter* p = params.find(h.param);
        if (p && last && p->value() == h.wrote) {
            if (h.claims.empty()) p->set(h.was);
            else p->setNormalized(h.claims.back().value), h.wrote = p->value();
        }
        if (h.claims.empty()) held.erase(held.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
}

void NoteLinks::run(std::uint64_t now)
{
    if (due.empty()) return;
    std::vector<Due> ready;
    for (std::size_t i = 0; i < due.size();) {
        if (due[i].frame > now) { ++i; continue; }
        ready.push_back(std::move(due[i]));
        due.erase(due.begin() + static_cast<std::ptrdiff_t>(i));
    }
    std::stable_sort(ready.begin(), ready.end(), [](const Due& a, const Due& b) { return a.frame < b.frame; });
    for (const Due& d : ready) {
        if (d.take) take(d);
        else give(d.key);
    }
}

void NoteLinks::clear()
{
    due.clear();
    while (!held.empty()) give(held.back().claims.back().key);
}

std::optional<float> NoteLinks::standing(const std::string& param) const
{
    for (const Held& h : held)
        if (h.param == param) {
            const Parameter* p = params.find(param);
            return p && p->value() != h.wrote ? p->value() : h.was;
        }
    return std::nullopt;
}
