#pragma once

#include "Avr.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <pthread.h>
#include <thread>

/// @file ACID/AVR/Shelf.hpp
/// @brief The user's programs: .hex (or .bin) files for an ATmega328P in a folder, looked at every other second by a thread of its
///        own. A program's number is what a session keeps, so it never changes: it is written down in the folder's numbers.txt.

namespace avrs {

/// @brief The folder.
class Shelf {
public:
    explicit Shelf(std::string folder) : dir(std::move(folder))
    {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        look();
    }
    /// @brief The folder's place: TWONK_AVR, or "avr" beside the folder of the cells.
    static std::string place()
    {
        if (const char* set = std::getenv("TWONK_AVR"); set && *set) return set;
        std::error_code ec;
        const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? "avr" : (self.parent_path().parent_path() / "avr").string();
    }
    /// @brief Reads what is new. True when anything is.
    bool look()
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        std::map<std::string, std::string> now;   // name -> size and time
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::string kind = it->path().extension().string();
            for (char& c : kind) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (kind != ".hex" && kind != ".bin") continue;
            std::error_code e;
            const auto size = it->file_size(e);
            const auto time = it->last_write_time(e).time_since_epoch().count();
            if (!e && size < 1u << 20) now[it->path().filename().string()] = std::to_string(size) + "." + std::to_string(time);
        }
        if (now == seen) return false;
        numbers(now);
        for (const auto& [name, stamp] : now) {
            const auto was = seen.find(name);
            if (was != seen.end() && was->second == stamp) continue;
            const auto at = number.find(name);
            if (at == number.end()) continue;   // the shelf is full
            std::ifstream f(dir + "/" + name, std::ios::binary);
            const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(f)), {});
            Avr::Own& o = list[static_cast<std::size_t>(at->second)];
            o.name = shown(name), o.bytes = avr::image(bytes.data(), bytes.size(), o.trouble, !isBin(name)), o.stamp = ++stamps;
        }
        for (const auto& [name, stamp] : seen)
            if (!now.count(name) && number.count(name)) list[static_cast<std::size_t>(number[name])] = Avr::Own{}, list[static_cast<std::size_t>(number[name])].stamp = ++stamps;
        seen = now;
        return true;
    }
    const Avr::Owns& all() const { return list; }

private:
    static bool isBin(const std::string& file) { return std::tolower(static_cast<unsigned char>(file[file.size() - 3])) == 'b'; }
    static std::string shown(const std::string& file)
    {
        std::string s = file.substr(0, std::min<std::size_t>(file.size() - 4, Avr::View::nameLength - 1));
        for (char& c : s) c = c == '_' ? ' ' : static_cast<unsigned char>(c) < 32 || static_cast<unsigned char>(c) > 126 ? '?' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s.empty() ? "?" : s;
    }
    void numbers(const std::map<std::string, std::string>& files)
    {
        const std::string to = dir + "/numbers.txt";
        if (number.empty()) {
            std::ifstream f(to);
            int n;
            for (std::string name; f >> n && std::getline(f >> std::ws, name);)
                if (n >= 0 && n < Avr::ownCount) number[name] = n;
        }
        bool more = false;
        for (const auto& [name, stamp] : files) {
            if (number.count(name)) continue;
            int n = 0;
            for (const auto& [other, its] : number) n = std::max(n, its + 1);
            if (n >= Avr::ownCount) continue;
            number[name] = n;
            more = true;
        }
        if (!more) return;
        {
            std::ofstream f(to + ".new");
            for (const auto& [name, n] : number) f << n << " " << name << "\n";
        }
        std::rename((to + ".new").c_str(), to.c_str());
    }
    std::string dir;
    Avr::Owns list;
    std::uint32_t stamps = 0;
    std::map<std::string, std::string> seen;
    std::map<std::string, int> number;
};

/// @brief The thread that looks. The sound takes a new list with @ref take and hands the old one back with @c giveBack.
class Librarian {
public:
    Librarian() : shelf(Shelf::place())
    {
        ready.store(new Avr::Owns(shelf.all()));
        pthread_attr_t attr;   // a small stack: a cell's memory is locked, and the usual 8 MB would all be kept
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 512 * 1024);
        running = pthread_create(&thread, &attr, [](void* self) -> void* { static_cast<Librarian*>(self)->work(); return nullptr; }, this) == 0;
        pthread_attr_destroy(&attr);
        if (!running) std::fprintf(stderr, "cell avr: no thread to look for programs with\n");
    }
    ~Librarian()
    {
        leaving.store(true);
        if (running) pthread_join(thread, nullptr);
        delete ready.exchange(nullptr);
        delete back.exchange(nullptr);
    }
    /// @brief A new list, or null. Only when the last one given back is gone.
    const Avr::Owns* take() { return back.load(std::memory_order_acquire) ? nullptr : ready.exchange(nullptr, std::memory_order_acq_rel); }
    void giveBack(const Avr::Owns* l) { back.store(l, std::memory_order_release); }

private:
    void work()
    {
        for (int turn = 1; !leaving.load(); ++turn) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            delete back.exchange(nullptr, std::memory_order_acq_rel);
            if (turn % 40 == 0 && shelf.look()) delete ready.exchange(new Avr::Owns(shelf.all()), std::memory_order_acq_rel);
        }
    }
    Shelf shelf;
    std::atomic<bool> leaving{false};
    std::atomic<const Avr::Owns*> ready{nullptr}, back{nullptr};
    pthread_t thread{};
    bool running = false;
};

}  // namespace avrs
