#pragma once

#include <map>
#include <memory>
#include <set>

#include "Faust.hpp"

/// @file Own.hpp
/// @brief Modules that are folders: `cells/99E/<name>/` with a processor.dsp, in Faust, a panel.lua if it has a face of its
///        own, and whatever else the two of them want. How to write one: scripture/brain/cells/modular-folder.md.
///
/// A slot of the rack (kind own) plays the folder whose number is its value "prog". A thread compiles the program, keeps
/// what it made for the next start, and makes it again whenever a file of the folder has changed; what played before
/// plays on until the new one is ready. The panel finds what there is in tables written beside the compiled programs.

/// @brief What such a program is written against: here, and as text for the compiler.
namespace ownFaust {
// clang-format off
TWONK_HERE_AND_TEXT(prelude,
struct Meta {
    virtual ~Meta() = default;
    virtual void declare(const char* key, const char* value) = 0;
};
struct Soundfile {
    void* fBuffers = nullptr;
    int* fLength = nullptr;
    int* fSR = nullptr;
    int* fOffset = nullptr;
    int fChannels = 0;
    int fParts = 0;
    bool fIsDouble = false;
};
struct UI {
    virtual ~UI() = default;
    virtual void control(char kind, const char* label, float* zone, float init, float min, float max, float step) = 0;
    virtual void declare(float* zone, const char* key, const char* value) = 0;
    virtual void sound(const char* label, const char* files, Soundfile** to) = 0;
    void openVerticalBox(const char*) {}
    void openHorizontalBox(const char*) {}
    void openTabBox(const char*) {}
    void closeBox() {}
    void addButton(const char* l, float* z) { control('b', l, z, 0, 0, 1, 1); }
    void addCheckButton(const char* l, float* z) { control('c', l, z, 0, 0, 1, 1); }
    void addHorizontalSlider(const char* l, float* z, float i, float a, float b, float s) { control('k', l, z, i, a, b, s); }
    void addVerticalSlider(const char* l, float* z, float i, float a, float b, float s) { control('k', l, z, i, a, b, s); }
    void addNumEntry(const char* l, float* z, float i, float a, float b, float s) { control('k', l, z, i, a, b, s); }
    void addHorizontalBargraph(const char* l, float* z, float a, float b) { control('m', l, z, a, a, b, 0); }
    void addVerticalBargraph(const char* l, float* z, float a, float b) { control('m', l, z, a, a, b, 0); }
    void addSoundfile(const char* l, const char* f, Soundfile** z) { sound(l, f, z); }
};
struct dsp {
    virtual ~dsp() = default;
    virtual int getNumInputs() = 0;
    virtual int getNumOutputs() = 0;
    virtual void init(int sample_rate) = 0;
    virtual void instanceClear() = 0;
    virtual void buildUserInterface(UI* ui) = 0;
    virtual void metadata(Meta* m) = 0;
    virtual void control() = 0;
    virtual void frame(float* inputs, float* outputs) = 0;
};
)
// clang-format on
#undef TWONK_HERE_AND_TEXT
}  // namespace ownFaust

namespace rack {

constexpr int ownKnobs = 16, ownIns = 8, ownOuts = 8, ownMeters = 4, ownPlaces = 256;

inline Panel ownPanel()
{
    static const std::vector<std::string> names = [] {
        std::vector<std::string> n;
        for (const auto& [letter, count] : {std::pair{'k', ownKnobs}, {'i', ownIns}, {'o', ownOuts}, {'g', ownMeters}})
            for (int i = 1; i <= count; ++i) n.push_back(letter + std::to_string(i));
        return n;
    }();
    Panel p{"ow", {}, {{"prog", "MODULE", 0, ownPlaces - 1, 0}, {"run", "RUNS", 0, 1, 1}}, {}, {}};
    std::size_t at = 0;
    // -1: where the program has it. Its place in its own range else, 0 to 1
    for (int i = 0; i < ownKnobs; ++i, ++at) p.settings.push_back({names[at].c_str(), names[at].c_str(), -1, 1, -1});
    for (int i = 0; i < ownIns; ++i, ++at) p.ins.push_back({names[at].c_str(), names[at].c_str()});
    for (int i = 0; i < ownOuts; ++i, ++at) p.outs.push_back({names[at].c_str(), names[at].c_str()});
    for (int i = 0; i < ownMeters; ++i, ++at) p.lamps.push_back(names[at].c_str());
    return p;
}

/// @brief What a program says of itself.
struct OwnInfo {
    struct Control {
        std::string id, unit;
        char kind = 'k';   ///< k a knob, b a button, c a switch, m a meter
        bool log = false;
        double init = 0, min = 0, max = 1, step = 0;
        std::vector<std::pair<std::string, double>> menu;
        double value(double t) const   ///< of its place in the range
        {
            t = std::clamp(t, 0.0, 1.0);
            if (!menu.empty()) return menu[std::min(menu.size() - 1, static_cast<std::size_t>(t * static_cast<double>(menu.size())))].second;
            double v = log ? min * std::pow(max / min, t) : min + (max - min) * t;
            if (step > 0.0 && (!log || step >= 1.0)) v = min + std::round((v - min) / step) * step;
            return std::clamp(v, std::min(min, max), std::max(min, max));
        }
        double place(double v) const
        {
            if (!menu.empty()) {
                std::size_t best = 0;
                for (std::size_t i = 0; i < menu.size(); ++i)
                    if (std::fabs(menu[i].second - v) < std::fabs(menu[best].second - v)) best = i;
                return (static_cast<double>(best) + 0.5) / static_cast<double>(menu.size());
            }
            if (max == min) return 0.0;
            return std::clamp(log ? std::log(v / min) / std::log(max / min) : (v - min) / (max - min), 0.0, 1.0);
        }
        void write(double v, char* to, std::size_t size) const
        {
            for (const auto& [name, x] : menu)
                if (std::fabs(x - v) < 1e-6) return void(std::snprintf(to, size, "%s", name.c_str()));
            if (kind != 'k') return void(std::snprintf(to, size, "%s", v > 0.5 ? "ON" : "OFF"));
            const bool kilo = std::fabs(v) >= 1000.0 && unit == "Hz";
            const double x = kilo ? v / 1000.0 : v;
            const int digits = kilo ? 2 : step >= 1.0 ? 0 : std::fabs(max - min) >= 100.0 ? 1 : 2;
            std::snprintf(to, size, "%.*f%s%s%s", digits, x, unit.empty() ? "" : " ", kilo ? "k" : "", unit.c_str());
        }
    };
    struct In {
        std::string id, kind;   ///< kind: audio, cv, gate, trigger or clock, "" for unsaid: a colour on the panel
        double without = 0.0;   ///< What it has with nothing plugged in, V.
    };
    std::vector<Control> knobs, meters;
    std::vector<In> ins;
    std::vector<In> outs;
};

/// @brief A sound file, or several, as Faust's soundfile() has them.
class OwnSound {
public:
    ownFaust::Soundfile as{};
    /// @brief The files one after the other; those that are no WAV are a moment of silence.
    explicit OwnSound(const std::vector<std::string>& files)
    {
        for (const std::string& f : files) add(f);
        if (length.empty()) add("");
        for (auto& c : samples) c.resize(c.size() + 4);   // (it may be read one past its end)
        for (std::size_t c = 0; c < channels; ++c) of.push_back(samples[c % 2].data());
        as.fBuffers = of.data(), as.fLength = length.data(), as.fSR = rate.data(), as.fOffset = offset.data();
        as.fChannels = channels, as.fParts = static_cast<int>(length.size());
    }
    OwnSound(const OwnSound&) = delete;
    OwnSound& operator=(const OwnSound&) = delete;
    static constexpr int channels = 64;   ///< Any number may be asked for: a file's own come round again.

private:
    void add(const std::string& file)
    {
        std::vector<std::vector<float>> got;
        int hz = 48000;
        if (!file.empty()) wav(file, got, hz);
        if (got.empty() || got[0].empty()) got.assign(1, std::vector<float>(1024, 0.0f));
        // the memory of a file is had once, however many channels are asked for: two of our own, the rest are those again
        const std::size_t from = samples[0].size(), n = got[0].size();
        for (std::size_t c = 0; c < 2; ++c) samples[c].insert(samples[c].end(), got[c % got.size()].begin(), got[c % got.size()].end());
        offset.push_back(static_cast<int>(from)), length.push_back(static_cast<int>(n)), rate.push_back(hz);
    }
    static void wav(const std::string& file, std::vector<std::vector<float>>& to, int& hz)
    {
        std::error_code ec;
        const auto size = std::filesystem::file_size(file, ec);
        if (ec || size < 44 || size > 64u << 20) return;
        std::ifstream f(file, std::ios::binary);
        std::vector<unsigned char> b(static_cast<std::size_t>(size));
        if (!f.read(reinterpret_cast<char*>(b.data()), static_cast<std::streamsize>(b.size()))) return;
        const auto u = [&](std::size_t at, int n) { std::uint32_t v = 0; for (int i = n; i-- > 0;) v = v << 8 | b[at + static_cast<std::size_t>(i)]; return v; };
        if (std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0) return;
        std::uint32_t kind = 0, chans = 0, bits = 0;
        for (std::size_t at = 12; at + 8 <= b.size();) {
            const std::size_t len = u(at + 4, 4), in = at + 8, end = std::min(in + len, b.size());
            if (std::memcmp(&b[at], "fmt ", 4) == 0 && end - in >= 16) {
                kind = u(in, 2), chans = u(in + 2, 2), hz = static_cast<int>(u(in + 4, 4)), bits = u(in + 14, 2);
                if (kind == 0xFFFE && end - in >= 26) kind = u(in + 24, 2);
            } else if (std::memcmp(&b[at], "data", 4) == 0) {
                const std::size_t each = bits / 8;
                if (chans < 1 || chans > 16 || !(kind == 1 && each >= 1 && each <= 4) == !(kind == 3 && each == 4)) return;
                const std::size_t n = (end - in) / (each * chans);
                to.assign(std::min<std::size_t>(chans, 2), std::vector<float>(n));
                for (std::size_t i = 0; i < n; ++i)
                    for (std::size_t c = 0; c < to.size(); ++c) {
                        const std::size_t p = in + (i * chans + c) * each;
                        const std::uint32_t v = u(p, static_cast<int>(each));
                        float x;
                        if (kind == 3) std::memcpy(&x, &v, 4);
                        else if (each == 1) x = (static_cast<float>(v) - 128.0f) / 128.0f;
                        else x = static_cast<float>(static_cast<std::int32_t>(v << (32 - 8 * each))) / 2147483648.0f;
                        to[c][i] = std::isfinite(x) ? x : 0.0f;
                    }
                return;
            }
            at = in + len + (len & 1);
        }
    }
    std::array<std::vector<float>, 2> samples;
    std::vector<int> length, rate, offset;
    std::vector<float*> of;

};

/// @brief A program in a slot: one of its own, with its state.
struct OwnEngine {
    std::unique_ptr<ownFaust::dsp> program;
    std::shared_ptr<const OwnInfo> info;
    std::vector<std::shared_ptr<OwnSound>> sounds;
    std::vector<float*> knobs, meters;
    int number = 0;
    std::string mark, key;                 ///< The file that says it has crashed, and what is in it: ready, a signal's handler makes none.
};

/// @brief A program that crashes takes the rack along, and would again at every start. So the one that was running then
///        is written down, and not begun again until its files have changed.
struct OwnCrash {
    inline static const OwnEngine* volatile inside = nullptr;   ///< The program running this moment.
    static void watch()
    {
        struct sigaction a{};
        a.sa_handler = &caught, a.sa_flags = static_cast<int>(SA_RESETHAND | SA_NODEFER);   // then as it would have been
        for (const int s : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT}) sigaction(s, &a, nullptr);
    }
    static void caught(int s)
    {
        if (const OwnEngine* e = inside) {
            const int f = open(e->mark.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
            if (f >= 0) (void)!write(f, e->key.data(), e->key.size()), close(f);
        }
        raise(s);
    }
};

class OwnModule final : public Module {
public:
    static constexpr double most = 12.0;
    ~OwnModule() override { delete next.load(), delete old.load(); }
    void prepare(double r) override
    {
        rate.store(static_cast<int>(std::lround(r)));
        if (now) now->program->init(rate.load()), steer();
    }
    void clear() override
    {
        out = {}, lamp = {};
        here.store(false);
        if (now) now->program->instanceClear();
    }
    void set(const float*, const float* s) override
    {
        std::copy_n(s + 2, ownKnobs, k.begin());
        const int n = static_cast<int>(std::lround(s[0]));
        runs = s[1] > 0.5f;
        if (n != wants.load()) wants.store(n);
        here.store(true);
        steer();
    }
    void begin(const cell::Io&) override
    {
        if (!old.load(std::memory_order_acquire))
            if (OwnEngine* e = next.exchange(nullptr, std::memory_order_acq_rel)) old.store(now.release(), std::memory_order_release), now.reset(e), steer();
        plays = runs && now && now->number == wants.load();   // (its last one goes silent while another is made)
        if (!plays) out = {}, lamp = {};
    }
    void sample(int) override
    {
        if (!plays) return;
        std::array<float, ownIns> i{};
        std::array<float, ownOuts> o{};
        const OwnInfo& about = *now->info;
        for (std::size_t c = 0; c < about.ins.size(); ++c) i[c] = static_cast<float>(has(static_cast<int>(c)) ? in[c] : about.ins[c].without);
        OwnCrash::inside = now.get();
        now->program->frame(i.data(), o.data());
        OwnCrash::inside = nullptr;
        bool sound = true;
        for (std::size_t c = 0; c < about.outs.size(); ++c) sound = sound && std::isfinite(o[c]), out[c] = std::clamp(static_cast<double>(o[c]), -most, most);
        if (!sound) now->program->instanceClear(), out = {};
    }
    void end(const cell::Io&) override
    {
        if (plays)
            for (std::size_t m = 0; m < now->meters.size(); ++m) lamp[m] = static_cast<double>(*now->meters[m]);
    }
    /// @brief Setting @p i: a knob's value in the program's own words.
    bool text(bool, int i, float v, char* to, std::size_t size) const override
    {
        const std::size_t n = static_cast<std::size_t>(i - 2);
        if (i < 2) return false;
        if (!now || n >= now->info->knobs.size()) return std::snprintf(to, size, "-") > 0;
        const OwnInfo::Control& c = now->info->knobs[n];
        c.write(v < 0.0f ? c.init : c.value(static_cast<double>(v)), to, size);
        return true;
    }
    float stands(int i, float v) const
    {
        const std::size_t n = static_cast<std::size_t>(i - 2);
        if (i < 2 || v >= 0.0f) return v;
        return now && n < now->info->knobs.size() ? static_cast<float>(now->info->knobs[n].place(now->info->knobs[n].init)) : 0.0f;
    }
    // ---- from the thread that compiles
    int wanted() const { return here.load() ? wants.load() : 0; }
    void offer(std::unique_ptr<OwnEngine> e) { delete next.exchange(e.release(), std::memory_order_acq_rel); }
    void sweep() { delete old.exchange(nullptr, std::memory_order_acq_rel); }
    std::atomic<int> rate{48000};

private:
    void steer()
    {
        if (!now) return;
        for (std::size_t i = 0; i < now->knobs.size(); ++i) {
            const OwnInfo::Control& c = now->info->knobs[i];
            *now->knobs[i] = static_cast<float>(k[i] < 0.0f ? c.init : c.value(static_cast<double>(k[i])));
        }
        now->program->control();
    }
    std::array<float, ownKnobs> k{};
    std::atomic<int> wants{0};
    std::atomic<bool> here{false};
    std::atomic<OwnEngine*> next{nullptr}, old{nullptr};
    std::unique_ptr<OwnEngine> now;
    bool runs = true, plays = false;
};

/// @brief The folders there are, and the thread that makes programs of them.
class Depot {
public:
    explicit Depot(std::vector<OwnModule*> all) : slots(std::move(all)), given(slots.size())
    {
        OwnCrash::watch();
        pthread_attr_t attr;   // a small stack: a cell's memory is locked
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1024 * 1024);
        running = pthread_create(&thread, &attr, [](void* self) -> void* { static_cast<Depot*>(self)->work(); return nullptr; }, this) == 0;
        pthread_attr_destroy(&attr);
    }
    ~Depot()
    {
        {
            const std::lock_guard<std::mutex> l(sleep);
            stop.store(true);
        }
        wake.notify_all();
        if (running) pthread_join(thread, nullptr);
    }
    /// @brief The user's own: TWONK_MODULES, or "99E" in the folder of the cells. With "-examples": those that come with the rack.
    static std::string folder()
    {
        if (const char* dir = std::getenv("TWONK_MODULES"); dir && *dir) return dir;
        std::error_code ec;
        const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? "99E" : (self.parent_path() / "99E").string();
    }
    /// @brief What is made of them: TWONK_MODULES_BUILT, or "modules.built" beside the folder of the cells.
    static std::string built()
    {
        if (const char* dir = std::getenv("TWONK_MODULES_BUILT"); dir && *dir) return dir;
        std::error_code ec;
        const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? "modules.built" : (self.parent_path().parent_path() / "modules.built").string();
    }
    /// @brief On the audio's thread, which does not wait: the folder's name, and how it is with it.
    struct Words {
        std::array<char, 40> name{}, state{};
    };
    Words tell(int n) const
    {
        Words w;
        const std::unique_lock<std::mutex> l(lock, std::try_to_lock);
        if (!l.owns_lock()) return news.store(true, std::memory_order_release), w;
        if (const auto at = words.find(n); at != words.end()) w = at->second;
        return w;
    }
    bool changed() { return news.exchange(false, std::memory_order_acq_rel); }

private:
    struct Program {
        std::string name, key;                        ///< key: of the files as they were when it was made
        ownFaust::dsp* (*make)() = nullptr;
        std::shared_ptr<const OwnInfo> info;
        std::map<std::string, std::shared_ptr<OwnSound>> sounds;
        std::string dir, state;
        unsigned revision = 0;
    };
    struct Reader final : ownFaust::UI {
        OwnInfo info;
        std::vector<float*> knobs, meters;
        std::map<float*, std::map<std::string, std::string>> about;
        std::vector<std::pair<std::string, ownFaust::Soundfile**>> files;
        void control(char kind, const char* label, float* zone, float init, float min, float max, float step) override
        {
            OwnInfo::Control c;
            c.id = label, c.kind = kind, c.init = init, c.min = min, c.max = max, c.step = step;
            const auto& a = about[zone];
            if (const auto u = a.find("unit"); u != a.end()) c.unit = u->second.substr(0, 8);
            if (const auto s = a.find("scale"); s != a.end()) c.log = s->second == "log" && min > 0.0f && max > min;
            if (const auto s = a.find("style"); s != a.end()) c.menu = menu(s->second);
            if (kind == 'm' ? info.meters.size() < ownMeters : info.knobs.size() < ownKnobs) (kind == 'm' ? info.meters : info.knobs).push_back(c), (kind == 'm' ? meters : knobs).push_back(zone);
            else ++over;
        }
        void declare(float* zone, const char* key, const char* value) override
        {
            if (zone) about[zone][key] = value;
        }
        void sound(const char* label, const char* list, ownFaust::Soundfile** to) override { files.emplace_back(*list ? list : label, to); }
        int over = 0;
        /// @brief "menu{'A':0;'B':1}"
        static std::vector<std::pair<std::string, double>> menu(const std::string& s)
        {
            std::vector<std::pair<std::string, double>> to;
            if (s.rfind("menu{", 0) != 0 && s.rfind("radio{", 0) != 0) return to;
            for (std::size_t at = s.find('\''); at != std::string::npos && to.size() < 32; at = s.find('\'', at)) {
                const std::size_t end = s.find('\'', at + 1);
                if (end == std::string::npos || end + 1 >= s.size()) break;
                to.emplace_back(capitals(s.substr(at + 1, end - at - 1), 23), std::atof(s.c_str() + end + 2));
                at = end + 1;
            }
            return to;
        }
    };
    static std::string capitals(const std::string& s, std::size_t most)
    {
        std::string to;
        for (char c : s)
            if (to.size() < most) to += static_cast<unsigned char>(c) < 32 ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return to;
    }
    static std::vector<std::string> split(const std::string& s, const char* at)
    {
        std::vector<std::string> to;
        for (std::size_t i = 0; i <= s.size();) {
            const std::size_t end = std::min(s.find_first_of(at, i), s.size());
            const std::size_t a = s.find_first_not_of(" \t", i), b = s.find_last_not_of(" \t", end == 0 ? 0 : end - 1);
            to.push_back(a == std::string::npos || a >= end ? "" : s.substr(a, b - a + 1));
            i = end + 1;
        }
        return to;
    }
    static std::string quoted(const std::string& s)
    {
        std::string to = "\"";
        for (char c : s) {
            char t[8];
            if (c == '"' || c == '\\' || static_cast<unsigned char>(c) < 32) std::snprintf(t, sizeof t, "\\%03d", static_cast<unsigned char>(c)), to += t;
            else to += c;
        }
        return to + "\"";
    }
    static bool goodName(const std::string& s)
    {
        return !s.empty() && s.size() < 40 && s[0] != '.' && s.find_first_of("/\\\"'\n\t") == std::string::npos;
    }
    static void put(const std::string& file, const std::string& text)   // whole or not at all: others read it
    {
        std::ofstream(file + ".new", std::ios::binary) << text;
        std::rename((file + ".new").c_str(), file.c_str());
    }
    static std::string get(const std::string& file)
    {
        std::ifstream f(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(f), {}};
    }

    void work()
    {
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 19);   // and so what it starts
        std::error_code ec;
        if (std::filesystem::is_directory(std::filesystem::path(folder()).parent_path() / "faust", ec)) std::filesystem::create_directories(folder(), ec);   // (where the cells are installed)
        std::filesystem::create_directories(built(), ec);
        while (!stop.load()) {
            look();
            for (std::size_t i = 0; i < slots.size() && !stop.load(); ++i) serve(i);
            for (OwnModule* m : slots) m->sweep();
            std::unique_lock<std::mutex> l(sleep);
            wake.wait_for(l, std::chrono::milliseconds(ticks++ < 4 ? 100 : 500), [this] { return stop.load(); });
        }
    }
    /// @brief The folders there are: the user's, and the examples that have no namesake there.
    void look()
    {
        std::map<std::string, std::string> found;
        for (const std::string& root : {folder() + "-examples", folder()}) {
            std::error_code ec;
            for (std::filesystem::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code e;
                const std::string name = it->path().filename().string();
                if (goodName(name) && std::filesystem::is_regular_file(it->path() / "processor.dsp", e)) found[name] = it->path().string();
            }
        }
        if (found == dirs && !dirs.empty()) return;
        dirs = found;
        bool first = numbers.empty();
        if (first) {
            std::ifstream f(built() + "/numbers.txt");
            int n;
            for (std::string name; f >> n && std::getline(f >> std::ws, name);)
                if (n >= 1 && n < ownPlaces) numbers[name] = n;
        }
        bool fresh = false;
        for (const auto& [name, dir] : dirs)
            if (!numbers.count(name)) {
                std::set<int> taken;
                for (const auto& [other, n] : numbers) taken.insert(n);
                int n = 1;
                while (taken.count(n)) ++n;
                if (n < ownPlaces) numbers[name] = n, fresh = true;
            }
        std::string list = "return {\n";
        if (fresh) {
            std::string s;
            for (const auto& [name, n] : numbers) s += std::to_string(n) + " " + name + "\n";
            put(built() + "/numbers.txt", s);
        }
        for (const auto& [name, dir] : dirs)
            if (const auto n = numbers.find(name); n != numbers.end()) list += "  { " + quoted(name) + ", " + std::to_string(n->second) + " },\n";
        put(built() + "/.list.lua", list + "}\n");
        {
            const std::lock_guard<std::mutex> l(lock);
            for (const auto& [name, n] : numbers) {
                Words& w = words[n];
                std::snprintf(w.name.data(), w.name.size(), "%s", name.c_str());
                if (!dirs.count(name)) std::snprintf(w.state.data(), w.state.size(), "NOT HERE");
                else if (std::strcmp(w.state.data(), "NOT HERE") == 0) w.state[0] = 0;
            }
        }
        news.store(true, std::memory_order_release);
    }
    /// @brief Another word whenever a file of the folder has changed.
    static std::string keyOf(const std::string& dir)
    {
        std::map<std::string, std::string> all;
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it(dir, ec), end; !ec && it != end && all.size() < 500; it.increment(ec)) {
            std::error_code e;
            if (!it->is_regular_file(e) || it->path().filename() == "panel.lua" || it->path().filename() == "compiler.log" || it->path().filename().string()[0] == '.') continue;
            all[it->path().string()] = std::to_string(it->file_size(e)) + " " + std::to_string(it->last_write_time(e).time_since_epoch().count());
        }
        std::uint64_t h = 14695981039346656037ull;
        const auto eat = [&](const std::string& s) { for (char c : s) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull; };
        eat(ownFaust::prelude), eat("1");
        for (const auto& [file, stamp] : all) eat(file), eat(stamp);
        char t[20];
        std::snprintf(t, sizeof t, "%016llx", static_cast<unsigned long long>(h));
        return t;
    }
    /// @brief The slot has what it wants, as its files are now.
    void serve(std::size_t slot)
    {
        const int n = slots[slot]->wanted();
        if (n <= 0) return void(given[slot] = {});
        const auto of = std::find_if(numbers.begin(), numbers.end(), [n](const auto& x) { return x.second == n; });
        if (of == numbers.end() || !dirs.count(of->first)) return say(n, "NOT HERE");
        Program& p = on[n];
        p.name = of->first, p.dir = dirs[of->first];
        const std::string key = keyOf(p.dir);
        if (key != p.key) {
            // a file that is just being copied changes again: not before it has been still for a look
            if (key != settling[n] && !p.key.empty()) return void(settling[n] = key);
            p.key = key;
            make(n, p);
        }
        if (!p.make || (given[slot].first == n && given[slot].second == p.revision)) return;
        const int rate = slots[slot]->rate.load();
        if (auto e = engine(p, rate)) {
            e->number = n, e->mark = built() + "/" + p.name + ".crashed", e->key = p.key;
            given[slot] = {n, p.revision};
            slots[slot]->offer(std::move(e));
            news.store(true, std::memory_order_release);
        }
    }
    void say(int n, const std::string& state)
    {
        {
            const std::lock_guard<std::mutex> l(lock);
            Words& w = words[n];
            if (state == w.state.data()) return;
            std::snprintf(w.state.data(), w.state.size(), "%s", state.c_str());
        }
        news.store(true, std::memory_order_release);
    }
    void fail(int n, const Program& p, const std::string& why, const std::string& log = {})
    {
        std::fprintf(stderr, "cell 99E: module %s: %s\n%s", p.name.c_str(), why.c_str(), log.c_str());
        put(p.dir + "/compiler.log", why + "\n" + log);   // where whoever writes it finds it, through the share too
        say(n, why);
    }
    void make(int n, Program& p)
    {
        const std::string at = built() + "/" + p.name, lib = at + "-" + p.key + ".so", log = p.dir + "/compiler.log";
        std::error_code ec;
        if (get(at + ".crashed") == p.key) return fail(n, p, "IT TOOK THE RACK DOWN");   // it stays so until a file changes
        if (!std::filesystem::exists(lib, ec)) {
            say(n, "COMPILING...");
            char made[] = "/tmp/twonk-module-XXXXXX";
            if (!mkdtemp(made)) return fail(n, p, "NO ROOM IN /TMP");
            struct Gone {
                const char* dir;
                ~Gone() { std::error_code e; std::filesystem::remove_all(dir, e); }
            } gone{made};
            const std::string code = std::string(made) + "/module.hpp", unit = std::string(made) + "/unit.cpp", so = std::string(made) + "/module.so", said = std::string(made) + "/log";
            const char* faust = std::getenv("TWONK_FAUST_PROGRAM");
            int r = runProgram({faust && *faust ? faust : "faust", "-lang", "cpp", "-single", "-os", "-ec", "-cn", "Yours", "-I", p.dir, p.dir + "/processor.dsp", "-o", code}, said, stop);
            if (stop.load()) return;
            if (r == 127) return fail(n, p, "FAUST IS NOT INSTALLED");
            if (r != 0) return fail(n, p, Workshop::reason(get(said)), get(said));
            std::ofstream(unit) << "#include <cstdint>\n" << ownFaust::prelude << "\nstatic Soundfile* defaultsound = nullptr;\n#include \"" << code << "\"\nextern \"C\" dsp* twonkMake() { return new Yours; }\n";
#if defined(__aarch64__)
            const char* cpu = "-mcpu=native";
#else
            const char* cpu = "-march=native";
#endif
            r = runProgram({"g++", "-std=c++20", "-O3", cpu, "-w", "-shared", "-fPIC", "-I", p.dir, "-o", so, unit}, said, stop);
            if (stop.load()) return;
            if (r == 127) return fail(n, p, "G++ IS NOT INSTALLED");
            if (r != 0) return fail(n, p, "G++ DOES NOT TAKE IT", get(said));
            // those of before go; what is still playing keeps its file
            for (std::filesystem::directory_iterator it(built(), ec), end; !ec && it != end; it.increment(ec)) {
                const std::string f = it->path().filename().string();
                if (f.size() == p.name.size() + 20 && f.rfind(p.name + "-", 0) == 0 && f.compare(f.size() - 3, 3, ".so") == 0) {
                    std::error_code e;
                    std::filesystem::remove(it->path(), e);
                }
            }
            std::filesystem::copy_file(so, lib + ".new", std::filesystem::copy_options::overwrite_existing, ec);
            if (ec || std::rename((lib + ".new").c_str(), lib.c_str()) != 0) return fail(n, p, "NO ROOM FOR IT");
        }
        void* h = dlopen(lib.c_str(), RTLD_NOW | RTLD_LOCAL);   // it stays: what it made may still play
        auto* maker = h ? reinterpret_cast<ownFaust::dsp* (*)()>(dlsym(h, "twonkMake")) : nullptr;
        if (!maker) return fail(n, p, "IT DOES NOT LOAD", std::string(dlerror()) + "\n");
        const std::unique_ptr<ownFaust::dsp> one(maker());
        const int ins = one->getNumInputs(), outs = one->getNumOutputs();
        if (ins > ownIns || outs > ownOuts) return fail(n, p, "AT MOST " + std::to_string(ownIns) + " IN, " + std::to_string(ownOuts) + " OUT");
        struct Said final : ownFaust::Meta {
            std::map<std::string, std::string> all;
            void declare(const char* k, const char* v) override { all[k] = v; }
        } said;
        one->metadata(&said);
        Reader r;
        one->buildUserInterface(&r);
        if (r.over > 0) return fail(n, p, "AT MOST " + std::to_string(ownKnobs) + " KNOBS, " + std::to_string(ownMeters) + " METERS");
        const auto names = [&](const char* key, int count, const char* otherwise) {
            std::vector<std::string> to = said.all.count(key) ? split(said.all[key], ",") : std::vector<std::string>{};
            to.resize(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i)
                if (to[static_cast<std::size_t>(i)].empty()) to[static_cast<std::size_t>(i)] = otherwise + std::to_string(i + 1);
            return to;
        };
        const auto jack = [](const std::string& s) {   // "vel:cv=10"
            const std::size_t e = std::min(s.find('='), s.size());
            const std::vector<std::string> n = split(s.substr(0, e), ":");
            return OwnInfo::In{n[0], n.size() > 1 ? n[1] : "", e < s.size() ? std::atof(s.c_str() + e + 1) : 0.0};
        };
        for (const std::string& s : names("ins", ins, "in")) r.info.ins.push_back(jack(s));
        for (const std::string& s : names("outs", outs, "out")) r.info.outs.push_back(jack(s));
        p.sounds.clear();
        for (const auto& [list, to] : r.files) {   // "{'a.wav';'b.wav'}": in the folder, nowhere else
            std::vector<std::string> files;
            for (std::string f : split(list, "{};'"))
                if (!f.empty()) files.push_back(f[0] == '/' || f.find("..") != std::string::npos ? "" : p.dir + "/" + f);
            p.sounds[list] = std::make_shared<OwnSound>(files);
        }
        p.make = maker, p.info = std::make_shared<const OwnInfo>(r.info), ++p.revision;
        // for the panel
        std::string t = "return { key = " + quoted(p.key) + ", name = " + quoted(said.all["name"] == "processor" ? "" : said.all["name"]) + ",\n  knobs = {\n";
        const auto number = [](double v) { char c[32]; std::snprintf(c, sizeof c, "%.9g", v); return std::string(c); };
        const auto controls = [&](const std::vector<OwnInfo::Control>& of) {
            for (const OwnInfo::Control& c : of) {
                t += "    { id = " + quoted(c.id) + ", kind = " + quoted(std::string(1, c.kind)) + ", unit = " + quoted(c.unit) + ", min = " + number(c.min) + ", max = " + number(c.max) + ", init = " + number(c.init) + ", step = " + number(c.step) + ", log = " + (c.log ? "true" : "false") + ", menu = {";
                for (const auto& [name, v] : c.menu) t += " " + quoted(name) + ",";
                t += " } },\n";
            }
        };
        controls(r.info.knobs), t += "  }, meters = {\n", controls(r.info.meters), t += "  }, ins = {";
        for (const auto& i : r.info.ins) t += " { " + quoted(i.id) + ", " + quoted(i.kind) + " },";
        t += " }, outs = {";
        for (const auto& o : r.info.outs) t += " { " + quoted(o.id) + ", " + quoted(o.kind) + " },";
        put(at + ".lua", t + " } }\n");
        std::filesystem::remove(log, ec);
        say(n, "PLAYS");
    }
    static std::unique_ptr<OwnEngine> engine(const Program& p, int rate)
    {
        auto e = std::make_unique<OwnEngine>();
        e->program.reset(p.make());
        Reader r;
        e->program->buildUserInterface(&r);
        for (const auto& [list, to] : r.files)
            if (const auto s = p.sounds.find(list); s != p.sounds.end()) *to = &s->second->as, e->sounds.push_back(s->second);
        e->program->init(rate);
        e->knobs = r.knobs, e->meters = r.meters, e->info = p.info;
        return e;
    }

    std::vector<OwnModule*> slots;
    std::vector<std::pair<int, unsigned>> given;        ///< Each slot's: which, and its revision.
    std::map<std::string, std::string> dirs;            ///< By name.
    std::map<std::string, int> numbers;                 ///< What a session knows them by: a name keeps its number.
    std::map<int, Program> on;
    std::map<int, std::string> settling;
    std::map<int, Words> words;
    mutable std::mutex lock;
    mutable std::atomic<bool> news{false};
    std::mutex sleep;
    std::condition_variable wake;
    std::atomic<bool> stop{false};
    int ticks = 0;
    pthread_t thread{};
    bool running = false;
};

}  // namespace rack
