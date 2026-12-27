#pragma once

/// @file Cards.hpp
/// @brief The user's cartridges: DX7 .syx files (32 voices, 4104 bytes, or one voice, 163) in a folder, looked at every
///        other second by a thread of its own. A cartridge's number is what a session keeps, so it never changes: it is
///        written down in the folder's numbers.txt.
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <pthread.h>
#include <string>
#include <thread>
#include <vector>

#include "Voice.hpp"

namespace dx {

constexpr int userCards = 48;

struct Card {
    std::string name;                               ///< empty: none there
    std::array<std::uint8_t, cardBytes> voices{};
};
using CardList = std::array<std::shared_ptr<const Card>, userCards>;

/// @brief One voice's 155 bytes, packed as in a cartridge.
inline void pack(const std::uint8_t* v, std::uint8_t* b)
{
    for (int op = 0; op < 6; ++op) {
        const std::uint8_t* o = v + op * 21;
        std::uint8_t* to = b + op * 17;
        std::copy_n(o, 11, to);
        to[11] = static_cast<std::uint8_t>((o[fLeftCurve] & 3) | (o[fRightCurve] & 3) << 2);
        to[12] = static_cast<std::uint8_t>((o[fRateKey] & 7) | (o[fDetune] & 15) << 3);
        to[13] = static_cast<std::uint8_t>((o[fAm] & 3) | (o[fVel] & 7) << 2);
        to[14] = o[fLevel];
        to[15] = static_cast<std::uint8_t>((o[fFixed] & 1) | (o[fCoarse] & 31) << 1);
        to[16] = o[fFine];
    }
    const std::uint8_t* c = v + commonAt;
    std::copy_n(c, 9, b + 102);
    b[111] = static_cast<std::uint8_t>((c[cFeedback] & 7) | (c[cKeySync] & 1) << 3);
    std::copy_n(c + cSpeed, 4, b + 112);
    b[116] = static_cast<std::uint8_t>((c[cLfoSync] & 1) | (c[cWave] & 7) << 1 | (c[cPitchSens] & 7) << 4);
    b[117] = c[cTranspose];
    std::copy_n(v + nameAt, 10, b + 118);
}

/// @brief The first cartridge in a file's bytes; if there is none, its single voices, up to 32. Null: neither.
inline std::shared_ptr<Card> read(const std::vector<std::uint8_t>& d)
{
    auto card = std::make_shared<Card>();
    const Voice none = plain();
    for (int i = 0; i < cardVoices; ++i) pack(none.data(), card->voices.data() + i * packedBytes);
    int singles = 0;
    for (std::size_t at = 0; at + 6 < d.size();) {
        if (d[at] != 0xF0) { ++at; continue; }
        const bool yamaha = d[at + 1] == 0x43 && (d[at + 2] & 0xF0) == 0;
        if (yamaha && d[at + 3] == 9 && at + 6 + cardBytes <= d.size()) {
            for (int i = 0; i < cardBytes; ++i) card->voices[static_cast<std::size_t>(i)] = d[at + 6 + static_cast<std::size_t>(i)] & 127;
            return card;
        }
        if (yamaha && d[at + 3] == 0 && at + 6 + 155 <= d.size() && singles < cardVoices) {
            pack(d.data() + at + 6, card->voices.data() + singles++ * packedBytes);
            at += 6 + 155;
        } else ++at;
    }
    if (singles > 0) return card;
    if (d.size() == static_cast<std::size_t>(cardBytes)) {   // the 32 voices alone, no message around them
        for (std::size_t i = 0; i < d.size(); ++i) card->voices[i] = d[i] & 127;
        return card;
    }
    return nullptr;
}

/// @brief The folder.
class Shelf {
public:
    explicit Shelf(std::string folder) : dir(std::move(folder))
    {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        look();
    }
    /// @brief The folder's place: TWONK_CARTRIDGES, or "cartridges" beside the folder of the cells.
    static std::string place()
    {
        if (const char* set = std::getenv("TWONK_CARTRIDGES"); set && *set) return set;
        std::error_code ec;
        const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? "cartridges" : (self.parent_path().parent_path() / "cartridges").string();
    }
    /// @brief Reads what is new. True when anything is.
    bool look()
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        std::map<std::string, std::string> now;   // name -> size and time
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string kind = it->path().extension().string();
            if (kind != ".syx" && kind != ".SYX") continue;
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
            auto card = read(bytes);
            if (card) card->name = shown(name);
            cards[static_cast<std::size_t>(at->second)] = std::move(card);
        }
        for (const auto& [name, stamp] : seen)
            if (!now.count(name) && number.count(name)) cards[static_cast<std::size_t>(number[name])] = nullptr;
        seen = now;
        return true;
    }
    const CardList& all() const { return cards; }

private:
    static std::string shown(const std::string& file)
    {
        std::string s = file.substr(0, std::min<std::size_t>(file.size() - 4, 16));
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
                if (n >= 0 && n < userCards) number[name] = n;
        }
        bool more = false;
        for (const auto& [name, stamp] : files) {
            if (number.count(name)) continue;
            int n = 0;
            for (const auto& [other, its] : number) n = std::max(n, its + 1);
            if (n >= userCards) continue;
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
    CardList cards;
    std::map<std::string, std::string> seen;
    std::map<std::string, int> number;
};

/// @brief The thread that looks. The sound takes a new list with @ref take and hands the old one back with @ref giveBack.
class Librarian {
public:
    Librarian() : shelf(Shelf::place())
    {
        ready.store(new CardList(shelf.all()));
        pthread_attr_t attr;   // a small stack: a cell's memory is locked, and the usual 8 MB would all be kept
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 512 * 1024);
        running = pthread_create(&thread, &attr, [](void* self) -> void* { static_cast<Librarian*>(self)->work(); return nullptr; }, this) == 0;
        pthread_attr_destroy(&attr);
        if (!running) std::fprintf(stderr, "cell dexed: no thread to look for cartridges with\n");
    }
    ~Librarian()
    {
        leaving.store(true);
        if (running) pthread_join(thread, nullptr);
        delete ready.exchange(nullptr);
        delete back.exchange(nullptr);
    }
    /// @brief A new list, or null. Only when the last one given back is gone.
    CardList* take() { return back.load(std::memory_order_acquire) ? nullptr : ready.exchange(nullptr, std::memory_order_acq_rel); }
    void giveBack(CardList* l) { back.store(l, std::memory_order_release); }

private:
    void work()
    {
        for (int turn = 1; !leaving.load(); ++turn) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            delete back.exchange(nullptr, std::memory_order_acq_rel);
            if (turn % 40 == 0 && shelf.look()) delete ready.exchange(new CardList(shelf.all()), std::memory_order_acq_rel);
        }
    }
    Shelf shelf;
    std::atomic<bool> leaving{false};
    std::atomic<CardList*> ready{nullptr}, back{nullptr};
    pthread_t thread{};
    bool running = false;
};

}  // namespace dx
