#include "InUse.hpp"

#include "Parameters.hpp"

#include <algorithm>
#include <cctype>

/// @file InUse.cpp
/// @brief See InUse.hpp.

namespace {

bool digits(const std::string& s, std::size_t from = 0)
{
    return s.size() > from && std::all_of(s.begin() + static_cast<std::ptrdiff_t>(from), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

std::vector<std::string> split(const std::string& id)
{
    std::vector<std::string> out;
    for (std::size_t at = 0; at <= id.size();) {
        const std::size_t dot = std::min(id.find('.', at), id.size());
        out.push_back(id.substr(at, dot - at));
        at = dot + 1;
    }
    return out;
}

bool isSlot(const std::string& part) { return part.rfind("fx", 0) == 0 && digits(part, 2); }

std::string lastPart(const std::string& place) { return place.substr(place.rfind('.') + 1); }   // the whole when there is no dot

}  // namespace

std::vector<std::string> InUse::placesOf(const std::string& id)
{
    const std::vector<std::string> part = split(id);
    const std::size_t n = part.size();
    if (n < 2) return {};
    const auto first = [&](std::size_t count) {
        std::string out = part[0];
        for (std::size_t i = 1; i < count; ++i) out += "." + part[i];
        return out;
    };
    std::vector<std::string> out;
    std::size_t at = 1;   // how much of the id names the place
    if (part[0] == "video") {
        out.push_back("video");
        if (part[1] == "param" && n >= 3) out.push_back(first(3));
        else if (part[1] == "fx" && n >= 4) out.push_back(first(3));   // the effect's switch itself: of the picture
        if (n >= 5 && part[n - 2] == "mod") out.push_back(id);         // a route's amount
        return out;
    }
    if (part[0] == "mod" && n >= 4) return {first(3)};
    if (n >= 3 && (digits(part[1]) || part[0] == "bus" || part[0] == "ctrlr" || part[0] == "synth")) at = 2;
    out.push_back(first(at));
    if (at == 1 && n >= 3 && part[0] == "e99" && part[1].rfind("out", 0) == 0) out.push_back(first(at = 2));
    for (std::size_t i = at; i + 1 < n; ++i) {
        const bool stage = part[i] == "eq" || part[i] == "comp";
        if (!isSlot(part[i]) && !(stage && part[i + 1] != "on" && i + 2 == n)) continue;
        out.push_back(first(i + 1));
        break;
    }
    return out;
}

InUse::InUse(const Parameters& params, Query query) : params(params), query(std::move(query))
{
    for (int i = 0; i < params.count(); ++i) {
        const Parameter& p = params.at(i);
        if (p.retired() || p.value() == p.defaultValue()) continue;
        const std::string& id = p.id();
        const std::vector<std::string> places = placesOf(id);
        if (places.empty()) continue;
        if (lastPart(id) != "look") moved.insert(places.front());   // which panel it has is no use of it
        if (const std::size_t send = id.rfind(".send."); send != std::string::npos && p.value() > 0.0f)
            sent.insert({"bus." + id.substr(send + 6), places.front()});
        if (places.front().rfind("bus.", 0) == 0 && places.size() == 2 && isSlot(lastPart(places[1]))) filled.insert(places.front());
    }
}

bool InUse::ask(const std::string& name) const
{
    const std::string last = lastPart(name);
    if (isSlot(last)) {
        const Parameter* type = params.find(name + ".type");
        return !type || type->intValue() > 0;
    }
    if (name.find('.') != std::string::npos && (last == "eq" || last == "comp")) {
        const Parameter* on = params.find(name + ".on");
        return !on || on->boolValue();
    }
    if (name.rfind("bus.", 0) == 0) {
        if (filled.count(name) != 0) return true;
        for (auto s = sent.lower_bound({name, ""}); s != sent.end() && s->first == name; ++s)
            if (place(s->second)) return true;
        return false;
    }
    return !query || query(name, *this);
}

bool InUse::place(const std::string& name) const
{
    if (const auto it = known.find(name); it != known.end()) return it->second;
    const bool is = ask(name);
    known[name] = is;
    return is;
}

bool InUse::has(const Parameter& param) const
{
    if (param.retired()) return false;
    for (const std::string& p : placesOf(param.id()))
        if (!place(p)) return false;
    return true;
}
