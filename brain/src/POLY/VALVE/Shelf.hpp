#pragma once

/// @file Shelf.hpp
/// @brief The tubes there are: the files of a folder, looked at again every other second. A tube's number is what a
///        session keeps, so it never changes: those that came with the cell have the first, a new file is given the
///        next, written down in the folder's numbers.txt.
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "Tube.hpp"

extern "C" const char valve_tubes[];

namespace valve {

constexpr int shelfSize = 48;
constexpr const char* ownTubes[] = {"2D21", "6N1P", "6N2P", "6AK5", "6AU6", "6BN6", "NUTUBE", "ECC83", "ECC82", "ECC88", "TL072", "NE5532", "LM1458", "LM358",
                                    "WIRE", "1N34A", "1N4148", "BAT41", "AD633", "MC1496", "CD4066", "STEEL", "NICKEL"};
constexpr int ownCount = 23;

class Shelf {
public:
    using Tubes = std::array<Tube, shelfSize>;   ///< a tube with no name: none there
    explicit Shelf(std::string folder) : dir(std::move(folder))
    {
        const char* text = valve_tubes;
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        for (int i = 0; i <= ownCount; ++i) {
            const std::string own = text;
            text += own.size() + 1;
            const std::string file = i < ownCount ? std::string(ownTubes[i]) + ".tube" : "README.txt";
            if (i < ownCount) tubes[static_cast<std::size_t>(i)] = named(own, ownTubes[i]);
            if (!std::filesystem::exists(dir + "/" + file, ec)) std::ofstream(dir + "/" + file) << own;
        }
        look();
    }
    /// @brief The folder's place: TWONK_TUBES, or "tubes" beside the folder of the cells.
    static std::string place()
    {
        if (const char* set = std::getenv("TWONK_TUBES"); set && *set) return set;
        std::error_code ec;
        const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? "tubes" : (self.parent_path().parent_path() / "tubes").string();
    }
    /// @brief Reads what is new. True when anything is.
    bool look()
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        std::map<std::string, std::string> now;   // name -> size and time
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->path().extension() != ".tube") continue;
            std::error_code e;
            const auto size = it->file_size(e);
            const auto time = it->last_write_time(e).time_since_epoch().count();
            if (!e) now[it->path().stem().string()] = std::to_string(size) + "." + std::to_string(time);
        }
        if (now == seen) return false;
        numbers(now);
        for (const auto& [name, stamp] : now) {
            const auto was = seen.find(name);
            if (was != seen.end() && was->second == stamp) continue;
            const auto at = number.find(name);
            if (at == number.end()) continue;   // the shelf is full
            std::ifstream f(dir + "/" + name + ".tube");
            std::string text(4096, '\0');
            f.read(text.data(), static_cast<std::streamsize>(text.size()));
            text.resize(static_cast<std::size_t>(std::max<std::streamsize>(0, f.gcount())));
            tubes[static_cast<std::size_t>(at->second)] = named(text, name);
        }
        for (const auto& [name, stamp] : seen)
            if (!now.count(name) && number.count(name) && number[name] >= ownCount) tubes[static_cast<std::size_t>(number[name])] = Tube{};
        seen = now;
        return true;
    }
    const Tubes& all() const { return tubes; }

private:
    static Tube named(const std::string& text, const std::string& name)
    {
        Tube t = parse(text);
        if (t.name.empty()) t.name = name.substr(0, 16);
        for (char& c : t.name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return t;
    }
    void numbers(const std::map<std::string, std::string>& files)
    {
        if (number.empty()) {
            for (int i = 0; i < ownCount; ++i) number[ownTubes[i]] = i;
            std::ifstream f(dir + "/numbers.txt");
            int n;
            for (std::string name; f >> n && std::getline(f >> std::ws, name);)
                if (n >= ownCount && n < shelfSize) number[name] = n;
        }
        bool more = false;
        for (const auto& [name, stamp] : files) {
            if (number.count(name)) continue;
            int n = ownCount;
            for (const auto& [other, its] : number) n = std::max(n, its + 1);
            if (n >= shelfSize) continue;
            number[name] = n;
            more = true;
        }
        if (!more) return;
        const std::string to = dir + "/numbers.txt";
        {
            std::ofstream f(to + ".new");
            for (const auto& [name, n] : number)
                if (n >= ownCount) f << n << " " << name << "\n";
        }
        std::rename((to + ".new").c_str(), to.c_str());
    }
    std::string dir;
    Tubes tubes;
    std::map<std::string, std::string> seen;
    std::map<std::string, int> number;
};

}  // namespace valve
