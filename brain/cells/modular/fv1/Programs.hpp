#pragma once

/// @file Programs.hpp
/// @brief Programs for the FV-1: the ones built in, and the user's own from a folder. SpinASM sources (.spn), images of
///        512 bytes each (.bin, an EEPROM's eight or any number), and Intel hex (.hex).
#include <pthread.h>
#include <sys/resource.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <fv1/fv1.h>
#include <fv1/spinasm.hpp>

namespace spin {

constexpr int words = FV1_PROGRAM_WORDS;
using Image = std::array<std::uint32_t, words>;

struct Program {
    std::string name;                     ///< empty: none there
    std::array<std::string, 3> pots;      ///< what each does, as its source says
    std::string error;                    ///< why it does not run; empty: it does
    Image image{};
    int instructions = 0;
    std::uint32_t revision = 0;           ///< another whenever it changes
};

inline std::string capitals(std::string s, std::size_t most)
{
    std::string to;
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        to += c == '_' || c == '\t' ? ' ' : u < 32 || u > 126 ? '?' : static_cast<char>(std::toupper(u));
    }
    const std::size_t a = to.find_first_not_of(' ');
    if (a == std::string::npos) return "";
    to = to.substr(a, most);
    return to.substr(0, to.find_last_not_of(' ') + 1);
}
/// @brief What a source's remarks call its pots: "; POT0 = tape time", ";pot 1: feedback".
inline std::array<std::string, 3> potsOf(const std::string& source)
{
    std::array<std::string, 3> to;
    std::size_t at = 0;
    while (at < source.size()) {
        const std::size_t end = std::min(source.find('\n', at), source.size());
        std::string line = source.substr(at, end - at);
        at = end + 1;
        const std::size_t remark = line.find(';');
        if (remark == std::string::npos) continue;
        line = capitals(line.substr(remark + 1), 200);
        std::size_t i = 0;
        while (i < line.size() && (line[i] == ';' || line[i] == ' ' || line[i] == '*')) ++i;
        if (line.compare(i, 3, "POT") != 0) continue;
        i += 3;
        while (i < line.size() && line[i] == ' ') ++i;
        if (i >= line.size() || line[i] < '0' || line[i] > '2') continue;
        const std::size_t pot = static_cast<std::size_t>(line[i++] - '0');
        while (i < line.size() && line[i] == ' ') ++i;
        if (i >= line.size() || (line[i] != '=' && line[i] != ':' && line[i] != '-') || !to[pot].empty()) continue;
        std::string s = line.substr(i + 1);
        s = capitals(s.substr(0, s.find_first_of(".,;/(<")), 100);
        while (s.size() > 17) {   // whole words, as many as there is room for
            const std::size_t space = s.rfind(' ');
            s = space == std::string::npos ? s.substr(0, 17) : s.substr(0, space);
        }
        to[pot] = s;
    }
    return to;
}
/// @brief How many of its instructions are not the empty ones at the end. Those are skipped with one jump: the chip takes
///        the time of all 128 whatever is in them, and what they leave is the same.
inline int trim(Image& image)
{
    constexpr std::uint32_t nothing = 0x00000011u;   // SKP 0, 0
    int last = words;
    while (last > 0 && image[static_cast<std::size_t>(last - 1)] == nothing) --last;
    for (int at = last; at < words;) {
        const int over = std::min(63, words - 1 - at);
        image[static_cast<std::size_t>(at)] = nothing | static_cast<std::uint32_t>(over) << 21;
        at += over + 1;
    }
    return last;
}
inline Image imageOf(const std::uint8_t* b)
{
    Image to;
    for (std::size_t i = 0; i < to.size(); ++i) to[i] = static_cast<std::uint32_t>(b[4 * i]) << 24 | static_cast<std::uint32_t>(b[4 * i + 1]) << 16 | static_cast<std::uint32_t>(b[4 * i + 2]) << 8 | b[4 * i + 3];
    return to;
}
inline bool runs(const Image& image)
{
    struct Gone { void operator()(fv1_engine* e) const { fv1_destroy(e); } };
    const std::unique_ptr<fv1_engine, Gone> e(fv1_create(nullptr));
    return e && fv1_load_words(e.get(), image.data(), image.size()) == FV1_OK;
}
/// @brief A coefficient written 1 or 2 is 1.0 or 2.0 to Spin's own assembler, and many programs have them. The one here takes
///        a whole number for the bits themselves, so they are written out for it. Lines stay where they are.
inline std::string spinReals(const std::string& source)
{
    std::string to;
    for (std::size_t at = 0; at < source.size();) {
        const std::size_t end = std::min(source.find('\n', at), source.size());
        std::string line = source.substr(at, end - at);
        at = end + 1;
        const std::size_t remark = std::min(line.find(';'), line.size());
        std::size_t word = line.find(':');
        word = line.find_first_not_of(" \t", word < remark ? word + 1 : 0);
        if (word < remark) {
            const std::size_t after = std::min(line.find_first_of(" \t", word), remark);
            const std::string what = capitals(line.substr(word, after - word), 8);
            int operand = -1;
            for (const char* s : {"RMPA", "LOG", "EXP", "SOF"}) operand = what == s ? 0 : operand;
            for (const char* s : {"RDA", "WRA", "WRAP", "RDAX", "RDFX", "WRAX", "WRHX", "WRLX", "MAXX"}) operand = what == s ? 1 : operand;
            std::size_t from = after;
            for (int k = 0; k < operand && from < remark; ++k) from = std::min(line.find(',', from), remark - 1) + 1;
            const std::size_t till = std::min(line.find(',', from), remark);
            if (operand >= 0 && from < till) {
                const std::string s = capitals(line.substr(from, till - from), 100);
                const char* real = s == "1" || s == "+1" ? " 1.0" : s == "-1" ? " -1.0" : s == "2" || s == "+2" ? " 1.99993" : s == "-2" ? " -2.0" : nullptr;
                if (real && s == "2" && (what == "RDA" || what == "WRA" || what == "WRAP" || what == "RMPA")) real = " 1.998";
                if (real) line.replace(from, till - from, real);
            }
        }
        to += line, to += '\n';
    }
    return to;
}
inline Program assemble(const std::string& name, const std::string& source)
{
    Program p;
    p.name = name, p.pots = potsOf(source);
    try {
        const auto made = fv1::spinasm::compile(spinReals(source));
        p.image = imageOf(made.image.data()), p.instructions = trim(p.image);
    } catch (const fv1::spinasm::CompileError& e) {
        p.error = e.what();
    } catch (const std::exception& e) {
        p.error = e.what();
    }
    if (p.error.empty() && !runs(p.image)) p.error = "NOT A PROGRAM";
    if (!p.error.empty()) p.error = capitals(p.error, 23);
    return p;
}
/// @brief The bytes of Intel hex, nothing if there is a mistake in it.
inline std::vector<std::uint8_t> fromHex(const std::string& text)
{
    std::vector<std::uint8_t> to;
    std::size_t base = 0;
    for (std::size_t at = text.find(':'); at != std::string::npos; at = text.find(':', at + 1)) {
        std::vector<int> b;
        for (std::size_t i = at + 1; i + 1 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i])) && std::isxdigit(static_cast<unsigned char>(text[i + 1])); i += 2) b.push_back(std::stoi(text.substr(i, 2), nullptr, 16));
        int sum = 0;
        for (int x : b) sum += x;
        if (b.size() < 5 || static_cast<int>(b.size()) != b[0] + 5 || (sum & 255) != 0) return {};
        const std::size_t to16 = static_cast<std::size_t>(b[1] << 8 | b[2]);
        if (b[3] == 1) break;
        if (b[3] == 2 && b[0] == 2) base = static_cast<std::size_t>(b[4] << 8 | b[5]) << 4;
        if (b[3] == 4 && b[0] == 2) base = static_cast<std::size_t>(b[4] << 8 | b[5]) << 16;
        if (b[3] != 0) continue;
        const std::size_t from = base + to16;
        if (from + 256 > 65536) return {};
        if (to.size() < from + static_cast<std::size_t>(b[0])) to.resize(from + static_cast<std::size_t>(b[0]), 0);
        for (std::size_t i = 0; i < static_cast<std::size_t>(b[0]); ++i) to[from + i] = static_cast<std::uint8_t>(b[4 + i]);
    }
    to.resize((to.size() + 511) / 512 * 512, 0);
    return to;
}

}  // namespace spin

#ifndef SPIN_NO_BUILT_IN
#include "programs.inc"

namespace spin {

constexpr int builtIns = static_cast<int>(std::size(builtInPrograms));
constexpr int firstOwn = 40;   ///< The user's own begin here: what is built in can still grow.
constexpr int places = 160;    ///< Programs there is room for: 20 pages of 8 on the panel.
static_assert(builtIns <= firstOwn);

/// @brief All programs, and the thread that looks into the user's folder every other second. A program's number is what a
///        session keeps, so a file never changes its number: they are written down in the folder's numbers.txt.
class Shelf {
public:
    Shelf()
    {
        for (int i = 0; i < builtIns; ++i) {
            const BuiltIn& b = builtInPrograms[i];
            Program& p = all[static_cast<std::size_t>(i)];
            p.name = b.name, p.pots = {b.pots[0], b.pots[1], b.pots[2]}, p.revision = static_cast<std::uint32_t>(i + 1);
            std::copy_n(b.image, words, p.image.begin()), p.instructions = trim(p.image);
        }
        pthread_attr_t attr;   // a small stack: a cell's memory is locked
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1024 * 1024);
        running = pthread_create(&thread, &attr, [](void* self) -> void* { static_cast<Shelf*>(self)->work(); return nullptr; }, this) == 0;
        pthread_attr_destroy(&attr);
    }
    ~Shelf()
    {
        {
            const std::lock_guard<std::mutex> l(sleep);
            leaving = true;
        }
        wake.notify_all();
        if (running) pthread_join(thread, nullptr);
    }
    /// @brief The user's own: TWONK_FV1, or "fv1" beside the folder of the cells.
    static std::string folder()
    {
        if (const char* dir = std::getenv("TWONK_FV1"); dir && *dir) return dir;
        std::error_code ec;
        const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? "fv1" : (self.parent_path().parent_path() / "fv1").string();
    }
    /// @brief A program's words. They are written on the audio's thread, so this never waits: if the folder's is just putting
    ///        one in, they are empty, and @ref changed has them asked for again.
    struct Words {
        std::array<char, 24> name{}, error{};
        std::array<std::array<char, 18>, 3> pots{};
    };
    Words tell(int n) const
    {
        Words w;
        if (n < 0 || n >= places) return w;
        const std::unique_lock<std::mutex> l(lock, std::try_to_lock);
        if (!l.owns_lock()) return news.store(true, std::memory_order_release), w;
        const Program& p = all[static_cast<std::size_t>(n)];
        const auto copy = [](const std::string& s, auto& to) { std::snprintf(to.data(), to.size(), "%s", s.c_str()); };
        copy(p.name, w.name), copy(p.error, w.error);
        for (std::size_t i = 0; i < 3; ++i) copy(p.pots[i], w.pots[i]);
        return w;
    }
    /// @brief On the audio's thread, which never waits: false if it is being written to just now. @p revision is that of
    ///        what the caller has, and becomes that of what is in @p to; 0 for nothing that runs.
    bool fetch(int n, std::uint32_t& revision, Image& to) const
    {
        const std::unique_lock<std::mutex> l(lock, std::try_to_lock);
        if (!l.owns_lock()) return false;
        const Program& p = all[static_cast<std::size_t>(std::clamp(n, 0, places - 1))];
        const std::uint32_t now = p.name.empty() || !p.error.empty() ? 0 : p.revision;
        if (now != revision && now != 0) to = p.image;
        revision = now;
        return true;
    }
    bool changed() { return news.exchange(false, std::memory_order_acq_rel); }

private:
    void work()
    {
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 19);
        std::error_code ec;
        if (std::filesystem::path(folder()).is_absolute() && std::filesystem::is_directory(std::filesystem::path(folder()).parent_path() / "cells" / "faust", ec)) std::filesystem::create_directories(folder(), ec);   // (where the cells are installed, not where they are tested)
        for (;;) {
            look();
            std::unique_lock<std::mutex> l(sleep);
            if (wake.wait_for(l, std::chrono::milliseconds(1500), [this] { return leaving; })) return;
        }
    }
    void look()
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        std::map<std::string, std::string> now;   // name -> size and time
        for (fs::directory_iterator it(folder(), ec), end; !ec && it != end; it.increment(ec)) {
            std::string kind = it->path().extension().string();
            for (char& c : kind) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (kind != ".spn" && kind != ".bin" && kind != ".hex") continue;
            std::error_code e;
            const auto size = it->file_size(e);
            const auto time = it->last_write_time(e).time_since_epoch().count();
            if (!e && size < 1u << 18) now[it->path().filename().string()] = std::to_string(size) + "." + std::to_string(time);
        }
        if (now == seen) return;
        for (const auto& [file, stamp] : now) {
            const auto was = seen.find(file);
            if (was != seen.end() && was->second == stamp) continue;
            std::ifstream f(folder() + "/" + file, std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(f)), {});
            put(file, made(file, bytes));
        }
        for (const auto& [file, stamp] : seen)
            if (!now.count(file)) put(file, {});
        seen = now;
    }
    static std::vector<Program> made(const std::string& file, const std::string& bytes)
    {
        const std::size_t dot = file.rfind('.');
        const std::string name = file.substr(0, dot);
        const char kind = static_cast<char>(std::tolower(static_cast<unsigned char>(file[dot + 1])));
        if (kind == 's') return {assemble(capitals(name, 23), bytes)};
        const std::vector<std::uint8_t> b = kind == 'h' ? fromHex(bytes) : std::vector<std::uint8_t>(bytes.begin(), bytes.end());
        std::vector<Program> to;
        for (std::size_t at = 0; at + 512 <= b.size() && to.size() < 8; at += 512) {
            Program p;
            p.name = capitals(name, b.size() > 512 ? 21 : 23) + (b.size() > 512 ? " " + std::to_string(to.size() + 1) : "");
            p.image = imageOf(b.data() + at), p.instructions = trim(p.image);
            if (!runs(p.image)) p.error = "NOT A PROGRAM";
            to.push_back(std::move(p));
        }
        if (to.empty()) {
            Program p;
            p.name = capitals(name, 23), p.error = kind == 'h' ? "NOT INTEL HEX" : "NOT 512 BYTES EACH";
            to.push_back(std::move(p));
        }
        return to;
    }
    /// @brief A file's programs in their places, "file" the first and "file#2" the next.
    void put(const std::string& file, std::vector<Program> programs)
    {
        for (std::size_t i = 0; i < 8; ++i) {
            const std::string key = i == 0 ? file : file + "#" + std::to_string(i + 1);
            const int n = numberOf(key, i < programs.size());
            if (n < 0) continue;
            Program p = i < programs.size() ? std::move(programs[i]) : Program{};
            p.revision = ++revisions;
            const std::lock_guard<std::mutex> l(lock);
            std::swap(all[static_cast<std::size_t>(n)], p);   // (the old one goes after the lock)
        }
        news.store(true, std::memory_order_release);
    }
    int numberOf(const std::string& key, bool make)
    {
        const std::string to = folder() + "/numbers.txt";
        if (numbers.empty()) {
            std::ifstream f(to);
            int n;
            for (std::string name; f >> n && std::getline(f >> std::ws, name);)
                if (n >= firstOwn && n < places) numbers[name] = n;
        }
        if (const auto at = numbers.find(key); at != numbers.end()) return at->second;
        if (!make) return -1;
        int n = firstOwn;
        for (const auto& [other, its] : numbers) n = std::max(n, its + 1);
        if (n >= places) return -1;
        numbers[key] = n;
        {
            std::ofstream f(to + ".new");
            for (const auto& [name, its] : numbers) f << its << " " << name << "\n";
        }
        std::rename((to + ".new").c_str(), to.c_str());
        return n;
    }
    std::array<Program, places> all;
    mutable std::mutex lock;
    std::mutex sleep;
    std::condition_variable wake;
    bool leaving = false, running = false;
    pthread_t thread{};
    mutable std::atomic<bool> news{false};
    std::uint32_t revisions = 1000;   // (after those built in)
    std::map<std::string, std::string> seen;
    std::map<std::string, int> numbers;
};

}  // namespace spin
#endif
