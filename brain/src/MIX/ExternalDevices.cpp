#include "ExternalDevices.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

/// @file ExternalDevices.cpp
/// @brief The library of effects on the desk, and its file: see ExternalDevices.hpp.

namespace {

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

std::string ExternalDevices::tidy(const std::string& name)
{
    std::string out;
    for (const char c : name)
        if (static_cast<unsigned char>(c) >= 32) out += c;
    const std::size_t from = out.find_first_not_of(' ');
    out = from == std::string::npos ? std::string() : out.substr(from, longestName);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

void ExternalDevices::load(std::string file)
{
    path = std::move(file);
    devices.clear();
    next = 1;
    std::ifstream in(path);
    bool known = false;   // the lines after a device that was left out are too
    for (std::string line; std::getline(in, line);) {
        std::istringstream fields(line);
        std::string key;
        fields >> key;
        if (key == "next") {
            int n = 0;
            if (fields >> n) next = std::max(next, n);
        } else if (key == "device") {
            Device d;
            known = false;
            if (!(fields >> d.id) || d.id < 1 || find(d.id)) continue;
            std::string rest;
            std::getline(fields, rest);
            d.name = tidy(rest);
            if (d.name.empty()) continue;
            for (int f = 0; f < external::fieldCount; ++f) d.values[static_cast<std::size_t>(f)] = external::info(f).def;
            next = std::max(next, d.id + 1);
            devices.push_back(std::move(d));
            known = true;
        } else if (known) {
            float value = 0.0f;
            for (int f = 0; f < external::fieldCount; ++f) {
                const external::FieldInfo& g = external::info(f);
                if (key == g.key && holds(f) && fields >> value && std::isfinite(value))
                    devices.back().values[static_cast<std::size_t>(f)] = std::clamp(value, g.min, g.max);
            }
        }
    }
    std::sort(devices.begin(), devices.end(), [](const Device& a, const Device& b) { return lower(a.name) < lower(b.name); });
}

const ExternalDevices::Device* ExternalDevices::find(int id) const
{
    for (const Device& d : devices)
        if (d.id == id) return &d;
    return nullptr;
}

const ExternalDevices::Device* ExternalDevices::find(const std::string& name) const
{
    const std::string wanted = lower(tidy(name));
    for (const Device& d : devices)
        if (lower(d.name) == wanted) return &d;
    return nullptr;
}

int ExternalDevices::save(const std::string& name, const Values& values)
{
    const std::string tidied = tidy(name);
    if (tidied.empty()) return 0;
    int id = 0;
    for (Device& d : devices)
        if (lower(d.name) == lower(tidied)) {
            d.name = tidied;
            d.values = values;
            id = d.id;
        }
    if (id == 0) {
        if (next > static_cast<int>(external::info(external::device).max)) return 0;
        id = next++;
        devices.push_back({id, tidied, values});
    }
    write();
    return id;
}

bool ExternalDevices::rename(int id, const std::string& name)
{
    const std::string tidied = tidy(name);
    const Device* other = find(tidied);
    if (tidied.empty() || (other && other->id != id)) return false;
    for (Device& d : devices)
        if (d.id == id) {
            d.name = tidied;
            write();
            return true;
        }
    return false;
}

void ExternalDevices::remove(int id)
{
    devices.erase(std::remove_if(devices.begin(), devices.end(), [id](const Device& d) { return d.id == id; }), devices.end());
    write();
}

bool ExternalDevices::same(const Device& d, const Values& values)
{
    for (int f = 0; f < external::fieldCount; ++f)
        if (holds(f) && std::fabs(d.values[static_cast<std::size_t>(f)] - values[static_cast<std::size_t>(f)]) > 0.005f) return false;
    return true;
}

void ExternalDevices::write()
{
    std::sort(devices.begin(), devices.end(), [](const Device& a, const Device& b) { return lower(a.name) < lower(b.name); });
    if (path.empty()) return;
    const std::string fresh = path + ".new";
    {
        std::ofstream out(fresh);
        out << "next " << next << "\n";
        for (const Device& d : devices) {
            out << "device " << d.id << " " << d.name << "\n";
            for (int f = 0; f < external::fieldCount; ++f)
                if (holds(f)) out << external::info(f).key << " " << d.values[static_cast<std::size_t>(f)] << "\n";
        }
        out.flush();
        if (!out) {   // a full disk: the old file stays
            std::fprintf(stderr, "external devices: %s could not be written\n", fresh.c_str());
            return;
        }
    }
    if (std::rename(fresh.c_str(), path.c_str()) != 0) std::fprintf(stderr, "external devices: %s could not be written\n", path.c_str());
}
