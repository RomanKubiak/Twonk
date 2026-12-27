#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include "Rack.hpp"

/// @file Faust.hpp
/// @brief The rack's modules written in Faust: the subtractive synth's VCO, VCF, ADSR, LFO, VCA and MIXER, FILTERS and BBD.
///
/// Each is a file, faust/<name>.dsp, and the C++ Faust makes of it (faust/generate.sh), which is built in here. A file
/// of the same name in the folder of the user's own (@ref Workshop::folder) takes its place while the rack plays: it is
/// compiled aside by the programs `faust` and `g++`, and put in when it is done; if it does not compile, what was
/// there plays on.

/// @brief What Faust's C++ is written against: here, and as text for what is compiled later, so both are the same.
#define TWONK_HERE_AND_TEXT(name, ...) \
    __VA_ARGS__                        \
    inline constexpr const char name[] = #__VA_ARGS__;
// clang-format off
TWONK_HERE_AND_TEXT(faustPrelude,
struct Meta { void declare(const char*, const char*) {} };
struct UI {
    virtual ~UI() = default;
    virtual void control(const char* label, float* zone) = 0;
    void openVerticalBox(const char*) {}
    void openHorizontalBox(const char*) {}
    void openTabBox(const char*) {}
    void closeBox() {}
    void declare(float*, const char*, const char*) {}
    void addButton(const char* l, float* z) { control(l, z); }
    void addCheckButton(const char* l, float* z) { control(l, z); }
    void addHorizontalSlider(const char* l, float* z, float, float, float, float) { control(l, z); }
    void addVerticalSlider(const char* l, float* z, float, float, float, float) { control(l, z); }
    void addNumEntry(const char* l, float* z, float, float, float, float) { control(l, z); }
    void addHorizontalBargraph(const char*, float*, float, float) {}
    void addVerticalBargraph(const char*, float*, float, float) {}
};
struct dsp {
    virtual ~dsp() = default;
    virtual int getNumInputs() = 0;
    virtual int getNumOutputs() = 0;
    virtual void init(int sample_rate) = 0;
    virtual void instanceClear() = 0;
    virtual void buildUserInterface(UI* ui) = 0;
    virtual void control() = 0;
    virtual void frame(float* inputs, float* outputs) = 0;
};
)
// clang-format on

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "faust/adsr.hpp"
#include "faust/bbd.hpp"
#include "faust/diodeladder.hpp"
#include "faust/korg35hpf.hpp"
#include "faust/korg35lpf.hpp"
#include "faust/lfo.hpp"
#include "faust/mixer.hpp"
#include "faust/mooghalfladder.hpp"
#include "faust/moogladder.hpp"
#include "faust/oberheim.hpp"
#include "faust/vca.hpp"
#include "faust/vcf.hpp"
#include "faust/vco.hpp"
#pragma GCC diagnostic pop

namespace rack {

/// @brief A Faust program: the kind of module it plays in, its file's name, and its value ("faust.<id>": the user's or not).
struct FaustProgram {
    Kind kind;
    const char* name;
    const char* id;
};
/// FILTERS has six, one for each of its models, in MODEL's order; the other kinds have one.
inline constexpr FaustProgram faustPrograms[] = {
    {vco, "vco", "vo"},                 {vcf, "vcf", "vf"},                         {adsr, "adsr", "ad"},
    {lfo, "lfo", "lf"},                 {vca, "vca", "va"},                         {mixer, "mixer", "mx"},
    {filters, "moogladder", "moog24"},  {filters, "mooghalfladder", "moog12"},      {filters, "diodeladder", "diode"},
    {filters, "korg35lpf", "korglp"},   {filters, "korg35hpf", "korghp"},           {filters, "oberheim", "oberheim"},
    {bbd, "bbd", "bd"},
};
static_assert(std::size(faustPrograms) == faustCount);
constexpr int faustFirst(Kind k)   ///< The first program of a kind.
{
    for (int i = 0; i < faustCount; ++i)
        if (faustPrograms[i].kind == k) return i;
    return -1;
}

inline Panel faustPanel(Kind kind)
{
    switch (kind) {
    case vco:
        return {"vo",
                {{"tune", "TUNE", -12, 12, 0, {}, "%+.2f ST"}, {"fine", "FINE", -100, 100, 0, {}, "%+.1f CT"}, {"pw", "WIDTH", 0, 1, 0.5f}, {"pwm", "PWM", 0, 1, 0.5f}, {"fm", "FM", 0, 1, 0}},
                {{"range", "RANGE", 0, 5, 3, {"LOW", "32'", "16'", "8'", "4'", "2'"}}, {"fmmode", "FM IS", 0, 1, 0, {"EXP", "LINEAR"}}},
                {{"voct", "V/OCT"}, {"fmin", "FM"}, {"pwmin", "PWM"}, {"sync", "SYNC"}},
                {{"saw", "SAW"}, {"pulse", "PULSE"}, {"tri", "TRI"}, {"sine", "SINE"}, {"sub", "SUB"}}};
    case vcf:
        return {"vf",
                {{"cutoff", "CUTOFF", 0, 1, 0.7f}, {"res", "RESONANCE", 0, 1, 0}, {"fm1", "FM 1", -1, 1, 0, {}, "%+.2f"}, {"fm2", "FM 2", -1, 1, 0, {}, "%+.2f"}, {"drive", "DRIVE", 0, 1, 0}},
                {},
                {{"in", "IN"}, {"voct", "V/OCT"}, {"fm1in", "FM 1"}, {"fm2in", "FM 2"}, {"resin", "RES"}},
                {{"lp24", "LP 24"}, {"lp12", "LP 12"}, {"bp", "BP"}, {"hp", "HP"}}};
    case adsr:
        return {"ad",
                {{"a", "ATTACK", 0, 1, 0.1f}, {"d", "DECAY", 0, 1, 0.6f}, {"s", "SUSTAIN", 0, 1, 0.6f}, {"r", "RELEASE", 0, 1, 0.55f}},
                {},
                {{"gate", "GATE"}, {"retrig", "RETRIG"}},
                {{"env", "ENV"}, {"inv", "-ENV"}}};
    case lfo:
        return {"lf",
                {{"rate", "RATE", 0, 1, 0.5f}, {"warp", "WARP", 0, 1, 0.5f}},
                {{"range", "RANGE", 0, 1, 0, {"SLOW", "FAST"}}},
                {{"ratein", "RATE"}, {"reset", "RESET"}},
                {{"sine", "SINE"}, {"tri", "TRI"}, {"saw", "SAW"}, {"square", "SQUARE"}, {"sh", "S&H"}, {"noise", "NOISE"}}};
    case vca:
        return {"va",
                {{"gain", "GAIN", 0, 1, 0}, {"amount", "CV", 0, 1, 1}},
                {{"resp", "CURVE", 0, 1, 0, {"LINEAR", "EXP"}}},
                {{"in", "IN"}, {"cv", "CV"}, {"vel", "VEL"}},
                {{"out", "OUT"}}};
    case filters:
        return {"fl",
                {{"cutoff", "CUTOFF", 0, 1, 0.7f}, {"res", "RESONANCE", 0, 1, 0}, {"fm1", "FM 1", -1, 1, 0, {}, "%+.2f"}, {"fm2", "FM 2", -1, 1, 0, {}, "%+.2f"}, {"drive", "DRIVE", 0, 1, 0}},
                {{"model", "MODEL", 0, 5, 0, {"MOOG LADDER", "MOOG HALF LADDER", "DIODE LADDER", "KORG 35 LOW-PASS", "KORG 35 HIGH-PASS", "OBERHEIM"}}},
                {{"in", "IN"}, {"voct", "V/OCT"}, {"fm1in", "FM 1"}, {"fm2in", "FM 2"}, {"resin", "RES"}},
                {{"out", "OUT"}, {"bp", "BP"}, {"hp", "HP"}, {"notch", "NOTCH"}}};
    case bbd:
        return {"bd",
                {{"delay", "DELAY CLOCK", 0, 1, 0.7f}, {"cv2", "CV 2", 0, 1, 0}, {"level", "LEVEL", 0, 1, 0.75f}, {"fb", "FEEDBACK", 0, 1, 0}, {"mix", "MIX", 0, 1, 0.5f}},
                {{"stages", "STAGES", 0, 5, 3, {"128", "256", "512", "1024", "2048", "4096"}},
                 {"pol1", "CV 1 IS", 0, 2, 2, {"-", "OFF", "+"}},
                 {"pol2", "CV 2 IS", 0, 2, 2, {"-", "OFF", "+"}},
                 {"polfb", "FEEDBACK IS", 0, 2, 2, {"-", "OFF", "+"}},
                 {"polmix", "MIX IS", 0, 2, 2, {"-", "OFF", "+"}},
                 {"track", "CLOCK", 0, 1, 0, {"1 V/OCT", "AS BUILT"}}},
                {{"cv1", "CV 1"}, {"cv2in", "CV 2"}, {"in1", "IN"}, {"in2", "IN"}, {"clkin", "CLK IN"}, {"fbin", "FB IN"}},
                {{"clk", "CLK"}, {"cv", "CV"}, {"bbd", "BBD"}, {"out", "MIX"}}};
    default:
        return {"mx",
                {{"l1", "1", 0, 1, 0.7f}, {"l2", "2", 0, 1, 0.7f}, {"l3", "3", 0, 1, 0.7f}, {"l4", "4", 0, 1, 0.7f}, {"master", "LEVEL", 0, 1, 0.5f}},
                {},
                {{"in1", "IN 1"}, {"in2", "IN 2"}, {"in3", "IN 3"}, {"in4", "IN 4"}},
                {{"out", "OUT"}, {"inv", "-OUT"}}};
    }
}

/// @brief One running copy of a Faust program, its controls found by the values' ids.
struct Engine {
    std::unique_ptr<dsp> program;
    std::array<float*, 16> zones{};   ///< The knobs, then the settings.
    Engine(std::unique_ptr<dsp> p, const Panel& panel, int rate) : program(std::move(p))
    {
        struct Find final : UI {
            const Panel& panel;
            std::array<float*, 16>& to;
            Find(const Panel& p, std::array<float*, 16>& z) : panel(p), to(z) {}
            void control(const char* label, float* zone) override
            {
                std::size_t n = 0;
                for (const auto* list : {&panel.knobs, &panel.settings})
                    for (const Value& v : *list) {
                        if (std::strcmp(v.id, label) == 0) to[n] = zone;
                        ++n;
                    }
            }
        } find(panel, zones);
        program->init(rate);
        program->buildUserInterface(&find);
    }
    void set(const float* knobs, std::size_t nk, const float* settings, std::size_t ns)
    {
        for (std::size_t i = 0; i < nk + ns; ++i)
            if (zones[i]) *zones[i] = i < nk ? knobs[i] : settings[i - nk];
        program->control();
    }
};
inline std::unique_ptr<dsp> builtIn(int program)
{
    static constexpr dsp* (*make[])() = {
        []() -> dsp* { return new Faust_vco; },        []() -> dsp* { return new Faust_vcf; },            []() -> dsp* { return new Faust_adsr; },
        []() -> dsp* { return new Faust_lfo; },        []() -> dsp* { return new Faust_vca; },            []() -> dsp* { return new Faust_mixer; },
        []() -> dsp* { return new Faust_moogladder; }, []() -> dsp* { return new Faust_mooghalfladder; }, []() -> dsp* { return new Faust_diodeladder; },
        []() -> dsp* { return new Faust_korg35lpf; },  []() -> dsp* { return new Faust_korg35hpf; },      []() -> dsp* { return new Faust_oberheim; },
        []() -> dsp* { return new Faust_bbd; },
    };
    static_assert(std::size(make) == faustCount);
    return std::unique_ptr<dsp>(make[program]());
}

/// @brief A module that runs a Faust program: volts in, volts out, a control for each knob. FILTERS has several, of
///        which the one its MODEL says runs.
class FaustModule final : public Module {
public:
    static constexpr double most = 12.0;   ///< The supply: no output goes past it.
    explicit FaustModule(Kind k) : kind(k), first(faustFirst(k)), panel(faustPanel(k))
    {
        for (int i = first; i < faustCount && faustPrograms[i].kind == k; ++i) slots.push_back(std::make_unique<Slot>());
    }
    void prepare(double r) override
    {
        rate.store(static_cast<int>(std::lround(r)));
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i]->own = std::make_unique<Engine>(builtIn(first + static_cast<int>(i)), panel, rate.load());
            if (slots[i]->yours) slots[i]->yours->program->init(rate.load());
        }
        steer();
    }
    void clear() override
    {
        out = {};
        for (auto& s : slots) s->clear();
    }
    void set(const float* k, const float* s) override
    {
        std::copy_n(k, panel.knobs.size(), knobs.begin()), std::copy_n(s, panel.settings.size(), settings.begin());
        const std::size_t m = kind == filters ? static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(settings[0])), 0, static_cast<int>(slots.size()) - 1)) : 0;
        if (m != model) model = m, slots[m]->clear();   // it starts from silence, not from when it last ran
        steer();
    }
    void begin(const cell::Io&) override
    {
        // a new one, once the last has been fetched to be thrown away
        Slot& s = *slots[model];
        if (!s.old.load(std::memory_order_acquire))
            if (Engine* e = s.next.exchange(nullptr, std::memory_order_acq_rel)) s.old.store(s.yours.release(), std::memory_order_release), s.yours.reset(e), steer();
        choose();
    }
    void sample(int) override
    {
        std::array<float, 16> i{};
        std::array<float, outsEach> o{};
        for (std::size_t k = 0; k < panel.ins.size(); ++k) i[k] = static_cast<float>(in[k]);
        if (kind == vca && !has(2)) i[2] = 10.0f;   // VEL with nothing in it: all of the CV
        if (kind == bbd)
            for (const int k : {4, 5})
                if (!has(k)) i[static_cast<std::size_t>(k)] = -100.0f;   // CLK IN and FB IN with nothing in them: its own clock, its own BBD OUT
        now->program->frame(i.data(), o.data());
        bool sound = true;
        for (std::size_t k = 0; k < panel.outs.size(); ++k) sound = sound && std::isfinite(o[k]), out[k] = std::clamp(static_cast<double>(o[k]), -most, most);
        if (!sound) now->program->instanceClear(), out = {};
    }
    bool text(bool knob, int i, float v, char* to, std::size_t size) const override
    {
        if (!knob) return false;
        const Value& k = panel.knobs[static_cast<std::size_t>(i)];
        const double x = static_cast<double>(v);
        const auto level = [&](double gain) {
            if (gain <= 1e-4) std::snprintf(to, size, "OFF");
            else std::snprintf(to, size, "%+.1f dB", 20.0 * std::log10(gain));
        };
        if (k.format) return false;
        if (kind == adsr && i != 2) {
            const double ms = std::pow(10.0, 4.0 * x);
            std::snprintf(to, size, ms < 10.0 ? "%.1f ms" : ms < 1000.0 ? "%.0f ms" : "%.2f s", ms < 1000.0 ? ms : ms * 0.001);
        } else if ((kind == vcf || kind == filters) && i == 0) {
            const double hz = 16.0 * std::exp2(10.0 * x);
            std::snprintf(to, size, hz < 1000.0 ? "%.0f Hz" : "%.2f kHz", hz < 1000.0 ? hz : hz * 0.001);
        } else if (kind == lfo && i == 0) {
            const double hz = 0.02 * std::pow(1000.0, x) * (settings[0] > 0.5f ? 50.0 : 1.0);
            std::snprintf(to, size, hz < 10.0 ? "%.2f Hz" : "%.0f Hz", hz);
        } else if (kind == bbd && i == 0) {   // the time without CV
            const double under = 9.0 - 9.0 * x, chip = static_cast<double>(settings[0]);
            const double s = 128.0 * std::exp2(chip) / ((chip > 3.5 ? 250000.0 : 450000.0) * std::exp2(settings[5] > 0.5f ? -under * (0.753 + 0.0533 * under) : -under));
            std::snprintf(to, size, s < 0.01 ? "%.2f ms" : s < 0.1 ? "%.1f ms" : s < 1.0 ? "%.0f ms" : "%.2f s", s < 1.0 ? s * 1000.0 : s);
        } else if (kind == mixer) level(i == 4 ? 4.0 * x * x : x * x);
        else std::snprintf(to, size, "%.0f %%", 100.0 * x);
        return true;
    }
    bool plays(int program) const { return faustPrograms[program].kind == kind; }
    /// @brief From the workshop's thread: play @p e from the next block on; clear away what it has replaced.
    void offer(int program, std::unique_ptr<Engine> e) { delete slots[static_cast<std::size_t>(program - first)]->next.exchange(e.release(), std::memory_order_acq_rel); }
    void sweep()
    {
        for (auto& s : slots) delete s->old.exchange(nullptr, std::memory_order_acq_rel);
    }
    /// @brief Whether the user's version of @p program is wanted, where there is one.
    void want(int program, bool yes)
    {
        if (plays(program)) slots[static_cast<std::size_t>(program - first)]->useYours = yes;
    }

    const Kind kind;
    const int first;
    const Panel panel;
    std::atomic<int> rate{48000};

private:
    struct Slot {
        std::unique_ptr<Engine> own, yours;
        std::atomic<Engine*> next{nullptr}, old{nullptr};
        bool useYours = true;
        ~Slot() { delete next.load(), delete old.load(); }
        void clear()
        {
            for (Engine* e : {own.get(), yours.get()})
                if (e) e->program->instanceClear();
        }
    };
    void choose() { now = slots[model]->useYours && slots[model]->yours ? slots[model]->yours.get() : slots[model]->own.get(); }
    void steer()
    {
        for (Engine* e : {slots[model]->own.get(), slots[model]->yours.get()})
            if (e) e->set(knobs.data(), panel.knobs.size(), settings.data(), panel.settings.size());
        choose();
    }
    std::array<float, 8> knobs{}, settings{};
    std::vector<std::unique_ptr<Slot>> slots;
    std::size_t model = 0;
    Engine* now = nullptr;
};

/// @brief Watches the user's folder, and compiles what is in it on a thread of its own, in programs of their own.
class Workshop {
public:
    enum State : int { nothing, busy, plays, failed };
    explicit Workshop(std::vector<FaustModule*> all) : modules(std::move(all))
    {
        for (auto& w : words) w[0] = 0;
        pthread_attr_t attr;   // a small stack: a cell's memory is locked
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 512 * 1024);
        running = pthread_create(&thread, &attr, [](void* self) -> void* { static_cast<Workshop*>(self)->work(); return nullptr; }, this) == 0;
        pthread_attr_destroy(&attr);
    }
    ~Workshop()
    {
        {
            const std::lock_guard<std::mutex> l(lock);
            stop.store(true);
        }
        wake.notify_all();
        if (running) pthread_join(thread, nullptr);
    }
    /// @brief The user's own: TWONK_FAUST, or "faust" beside the folder of the cells.
    static std::string folder()
    {
        if (const char* dir = std::getenv("TWONK_FAUST"); dir && *dir) return dir;
        std::error_code ec;
        const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? "faust" : (self.parent_path().parent_path() / "faust").string();
    }
    /// @brief The files that come with the rack, for those of the user's that import from them: beside the cells.
    static std::string kit()
    {
        if (const char* dir = std::getenv("TWONK_FAUST_KIT"); dir && *dir) return dir;
        std::error_code ec;
        const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? "cells/faust" : (self.parent_path() / "faust").string();
    }
    int state(int which) const { return states[static_cast<std::size_t>(which)].load(std::memory_order_acquire); }
    /// @brief What to show of it. The words are written before the state, and not again while it is @ref failed.
    void text(int which, bool wanted, char* to, std::size_t size) const
    {
        const int s = state(which);
        std::snprintf(to, size, "%s", s == busy ? "COMPILING..." : s == failed ? words[static_cast<std::size_t>(which)].data() : s == nothing ? "FAUST" : wanted ? "FAUST: YOURS" : "FAUST: BUILT IN");
    }
    /// @brief Once after anything has changed.
    bool changed() { return news.exchange(false, std::memory_order_acq_rel); }

private:
    void work()
    {
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 19);   // and so what it starts
        std::array<std::filesystem::file_time_type, faustCount> seen{};
        while (!stop.load()) {
            for (int k = 0; k < faustCount && !stop.load(); ++k) {
                const std::size_t i = static_cast<std::size_t>(k);
                const std::string file = folder() + "/" + faustPrograms[k].name + ".dsp";
                std::error_code ec;
                const auto when = std::filesystem::last_write_time(file, ec);
                if (ec) {
                    if (state(k) != nothing) give(k, nullptr), show(k, nothing);
                    seen[i] = {};
                } else if (when != seen[i]) seen[i] = when, make(k, file);
            }
            for (FaustModule* m : modules) m->sweep();
            std::unique_lock<std::mutex> l(lock);
            wake.wait_for(l, std::chrono::milliseconds(700), [this] { return stop.load(); });
        }
    }
    void show(int k, State s) { states[static_cast<std::size_t>(k)].store(s, std::memory_order_release), news.store(true, std::memory_order_release); }
    /// @brief A copy for each module of the kind; without a maker, the built-in one again.
    void give(int k, dsp* (*make)())
    {
        for (FaustModule* m : modules) {
            if (!m->plays(k)) continue;
            m->offer(k, std::make_unique<Engine>(make ? std::unique_ptr<dsp>(make()) : builtIn(k), m->panel, m->rate.load()));
        }
    }
    void fail(int k, const std::string& why, const std::string& log)
    {
        std::array<char, cell::textSize>& w = words[static_cast<std::size_t>(k)];
        std::snprintf(w.data(), w.size(), "%s", why.c_str());
        std::fprintf(stderr, "cell 99E: %s.dsp: %s\n%s", faustPrograms[k].name, why.c_str(), log.c_str());
        show(k, failed);
    }
    void make(int k, const std::string& file)
    {
        show(k, busy);
        char dir[] = "/tmp/twonk-faust-XXXXXX";
        if (!mkdtemp(dir)) return fail(k, "NO ROOM IN /TMP", "");
        struct Gone {
            const char* dir;
            ~Gone() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
        } gone{dir};
        const std::string at = dir, log = at + "/log", code = at + "/yours.hpp", unit = at + "/unit.cpp", lib = at + "/yours.so";
        const char* faust = std::getenv("TWONK_FAUST_PROGRAM");
        int r = start({faust && *faust ? faust : "faust", "-lang", "cpp", "-single", "-os", "-ec", "-cn", "Yours", "-I", kit(), file, "-o", code}, log);
        if (r == 127) return fail(k, "FAUST IS NOT INSTALLED", "");
        if (r != 0) return stop.load() ? void() : fail(k, reason(read(log)), read(log));
        std::ofstream(unit) << faustPrelude << "\n#include \"" << code << "\"\nextern \"C\" dsp* twonkMake() { return new Yours; }\n";
#if defined(__aarch64__)
        const char* cpu = "-mcpu=native";
#else
        const char* cpu = "-march=native";
#endif
        r = start({"g++", "-std=c++20", "-O3", cpu, "-w", "-shared", "-fPIC", "-o", lib, unit}, log);
        if (r == 127) return fail(k, "G++ IS NOT INSTALLED", "");
        if (r != 0) return stop.load() ? void() : fail(k, "G++ DOES NOT TAKE IT", read(log));
        void* h = dlopen(lib.c_str(), RTLD_NOW | RTLD_LOCAL);   // it stays: what it made may still play
        dsp* (*maker)() = h ? reinterpret_cast<dsp* (*)()>(dlsym(h, "twonkMake")) : nullptr;
        if (!maker) return fail(k, "IT DOES NOT LOAD", std::string(dlerror()) + "\n");
        const Panel p = faustPanel(faustPrograms[k].kind);
        const std::unique_ptr<dsp> one(maker());
        if (one->getNumInputs() != static_cast<int>(p.ins.size()) || one->getNumOutputs() != static_cast<int>(p.outs.size())) return fail(k, "NEEDS " + std::to_string(p.ins.size()) + " IN, " + std::to_string(p.outs.size()) + " OUT", "");
        give(k, maker);
        show(k, plays);
    }
    static std::string read(const std::string& file)
    {
        std::ifstream f(file);
        std::stringstream s;
        s << f.rdbuf();
        return s.str();
    }
    /// @brief "vca.dsp:14 : ERROR : syntax error, ..." as "LINE 14: SYNTAX ERROR".
    static std::string reason(const std::string& log)
    {
        std::string s = "FAUST DOES NOT TAKE IT";
        const std::size_t e = log.find("ERROR : ");
        if (e == std::string::npos) return s;
        const std::size_t c = log.rfind(".dsp:", e);
        const int line = c == std::string::npos ? 0 : std::atoi(log.c_str() + c + 5);
        s = (line > 0 ? "LINE " + std::to_string(line) + ": " : "") + log.substr(e + 8, log.find_first_of(",\n", e + 8) - e - 8);
        for (char& x : s) x = static_cast<char>(std::toupper(static_cast<unsigned char>(x)));
        return s;
    }
    /// @brief Run a program to its end, what it says into @p log: what it returns, 127 when there is none of that name.
    int start(const std::vector<std::string>& words, const std::string& log)
    {
        std::vector<char*> args;
        for (const std::string& w : words) args.push_back(const_cast<char*>(w.c_str()));
        args.push_back(nullptr);
        posix_spawn_file_actions_t files;
        posix_spawn_file_actions_init(&files);
        posix_spawn_file_actions_addopen(&files, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        posix_spawn_file_actions_adddup2(&files, 1, 2);
        posix_spawn_file_actions_addclosefrom_np(&files, 3);
        pid_t child = 0;
        const int err = posix_spawnp(&child, args[0], &files, nullptr, args.data(), environ);
        posix_spawn_file_actions_destroy(&files);
        if (err != 0) return 127;
        int status = 0;
        for (int waited = 0;; ++waited) {
            const pid_t p = waitpid(child, &status, WNOHANG);
            if (p == child) break;
            if (p < 0 || stop.load() || waited > 6000) {   // a minute
                kill(child, SIGKILL), waitpid(child, &status, 0);
                return -1;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

    std::vector<FaustModule*> modules;
    std::array<std::atomic<int>, faustCount> states{};
    std::array<std::array<char, cell::textSize>, faustCount> words{};
    std::atomic<bool> stop{false}, news{false};
    std::mutex lock;
    std::condition_variable wake;
    pthread_t thread{};
    bool running = false;
};

}  // namespace rack
