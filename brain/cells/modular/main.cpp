/// @file main.cpp
/// @brief modular: the 99€ page's rack - every module and every cable in one program, computed sample by sample, so
///        that a cable costs at most one sample wherever it goes, feedback included.
///        See scripture/brain/cells/modular.md.
#include <memory>

#include "Describe.hpp"

namespace rack {

class RackCell final : public cell::Processor {
public:
    RackCell()
    {
        cell::Descriptor d{};
        describe(d);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) v[i] = d.params[i].def;
        for (std::size_t m = 0; m < made.size(); ++m) {
            switch (list[m].kind) {
            case collide4: made[m] = std::make_unique<Collide4>(); break;
            case midiCv: made[m] = std::make_unique<MidiCv>(); break;
            case mult: made[m] = std::make_unique<Mult>(); break;
            case bxr: made[m] = std::make_unique<Bxr>(); break;
            case baby: made[m] = std::make_unique<Baby>(); break;
            case envelator: made[m] = std::make_unique<Envelator>(); break;
            case borg: made[m] = std::make_unique<Borg>(); break;
            case mixolator: made[m] = std::make_unique<Mixolator>(); break;
            case woggle: made[m] = std::make_unique<Woggle>(); break;
            case audioIo: made[m] = std::make_unique<AudioIo>(); break;
            case scope: made[m] = std::make_unique<Scope>(); break;
            case spinFv1: made[m] = std::make_unique<Spin>(chips); break;
            case decay: made[m] = std::make_unique<Decay>(); break;
            case cvMidi: made[m] = std::make_unique<CvMidi>(); break;
            default: {
                auto f = std::make_unique<FaustModule>(list[m].kind);
                blocks.push_back(f.get()), made[m] = std::move(f);
                break;
            }
            }
        }
        owner.fill(-1);
        for (int m = 0; m < modules; ++m) {
            const Panel& p = panelOf(list[m].kind);
            const Layout::Of& of = layout().of[static_cast<std::size_t>(m)];
            std::fill_n(owner.begin() + of.knobs, p.knobs.size(), m);
            std::fill_n(owner.begin() + of.at, 1 + p.settings.size() + p.ins.size(), m);
        }
        bx1 = static_cast<int>(std::find_if(std::begin(list), std::end(list), [](const Place& p) { return p.kind == bxr; }) - std::begin(list));
        sc1 = static_cast<int>(std::find_if(std::begin(list), std::end(list), [](const Place& p) { return p.kind == scope; }) - std::begin(list));
        dc1 = static_cast<int>(std::find_if(std::begin(list), std::end(list), [](const Place& p) { return p.kind == decay; }) - std::begin(list));
        io1 = static_cast<int>(std::find_if(std::begin(list), std::end(list), [](const Place& p) { return p.kind == audioIo; }) - std::begin(list));
    }
    void prepare(float sampleRate) override
    {
        if (sampleRate > 0.0f) rate = static_cast<double>(sampleRate);
        for (auto& m : made) m->prepare(rate);
        apply();
        if (!shop) shop = std::make_unique<Workshop>(blocks);
    }
    void reset() override
    {
        for (auto& m : made) m->clear();
    }
    void setParams(const float* values, int count) override
    {
        bool moved = false;
        for (int i = 0; i < count && i < layout().count; ++i)
            if (std::isfinite(values[i]) && v[static_cast<std::size_t>(i)] != values[i]) v[static_cast<std::size_t>(i)] = values[i], moved = true;
        if (moved) apply();
    }
    void process(const cell::Io& io) override
    {
        const int n = static_cast<int>(std::min(io.frames, static_cast<unsigned>(cell::maxFrames)));
        for (std::size_t c = 0; c < 8; ++c) std::fill_n(io.out[c], n, 0.0f);
        for (int k = 0; k < runs; ++k) order[static_cast<std::size_t>(k)]->begin(io);
        unsigned e = 0;
        for (int f = 0; f < n; ++f) {
            for (; e < io.midiCount && io.midi[e].frame <= static_cast<std::uint32_t>(f); ++e) hear(io.midi[e]);
            for (int k = 0; k < runs; ++k) {
                const Wires& w = wires[static_cast<std::size_t>(k)];
                Module& m = *order[static_cast<std::size_t>(k)];
                for (int i = 0; i < w.count; ++i) m.in[w.to[static_cast<std::size_t>(i)]] = *w.from[static_cast<std::size_t>(i)];
                m.sample(f);
            }
        }
        for (; e < io.midiCount; ++e) hear(io.midi[e]);
        for (int k = 0; k < runs; ++k) order[static_cast<std::size_t>(k)]->end(io);
        if (io.traces)
            for (std::size_t s = 0; s < 2; ++s) scopeOf(s).show(io.traces + 2 * s);
    }
    void readMeters(float* to, int count) override
    {
        const Layout& l = layout();
        if (count < l.meters) return;
        for (int m = 0; m < modules; ++m) {
            const std::size_t outs = panelOf(list[m].kind).outs.size();
            for (std::size_t o = 0; o < outs; ++o) to[static_cast<std::size_t>(l.of[static_cast<std::size_t>(m)].meters) + o] = static_cast<float>(made[static_cast<std::size_t>(m)]->out[o]);
        }
        for (int c = 0; c < 2; ++c) {
            Collide4& x = static_cast<Collide4&>(*made[static_cast<std::size_t>(c)]);
            to[l.level + c] = static_cast<float>(x.level), to[l.over + c] = x.over ? 1.0f : 0.0f;
            x.level = 0.0, x.over = false;
        }
        for (std::size_t b = 0; b < 2; ++b) {
            Bxr& x = static_cast<Bxr&>(*made[static_cast<std::size_t>(bx1) + b]);
            for (std::size_t g = 0; g < 2; ++g) to[static_cast<std::size_t>(l.flashes) + 2 * b + g] = static_cast<float>(x.flash[g] / Bxr::full), x.flash[g] = 0.0;
        }
        for (std::size_t s = 0; s < 4; ++s) to[static_cast<std::size_t>(l.hertz) + s] = static_cast<float>(scopeOf(s / 2).hertz(s % 2));
        for (std::size_t n = 0; n < 2; ++n) {
            const Decay& x = static_cast<const Decay&>(*made[static_cast<std::size_t>(dc1) + n]);
            to[static_cast<std::size_t>(l.counts) + 2 * n] = static_cast<float>(x.clicks % 65536), to[static_cast<std::size_t>(l.counts) + 2 * n + 1] = static_cast<float>(x.each);
        }
        for (std::size_t m = 0; m < made.size(); ++m)
            for (std::size_t i = 0; i < panelOf(list[m].kind).lamps.size(); ++i) to[static_cast<std::size_t>(l.of[m].lamps) + i] = static_cast<float>(made[m]->lamp[i]);
        AudioIo& a = static_cast<AudioIo&>(*made[static_cast<std::size_t>(io1)]);
        for (std::size_t o = 0; o < 4; ++o) to[static_cast<std::size_t>(l.outLevels) + o] = static_cast<float>(a.peak[o]), a.peak[o] = 0.0;
    }
    bool changed() override { return static_cast<int>(shop && shop->changed()) + static_cast<int>(chips.changed()) > 0; }   // (both are asked)
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const Layout& l = layout();
        const int whose = index >= 0 && index < l.count ? owner[static_cast<std::size_t>(index)] : -1;
        if (whose >= 0) {
            const int m = whose;
            const Panel& p = panelOf(list[m].kind);
            const Layout::Of& of = l.of[static_cast<std::size_t>(m)];
            if (index >= of.jacks && index < of.jacks + static_cast<int>(p.ins.size())) {
                std::snprintf(to, size, "%s", outName(static_cast<int>(std::lround(value))).c_str());
                return;
            }
            const bool knob = index >= of.knobs && index < of.knobs + static_cast<int>(p.knobs.size());
            if (!knob && (index < of.settings || index >= of.settings + static_cast<int>(p.settings.size()))) {   // its place
                std::snprintf(to, size, "%.0f", static_cast<double>(value));
                return;
            }
            const int at = index - (knob ? of.knobs : of.settings);
            const Value& what = (knob ? p.knobs : p.settings)[static_cast<std::size_t>(at)];
            if (list[m].kind == audioIo && knob && value <= -23.95f) std::snprintf(to, size, "OFF");
            else if (!made[static_cast<std::size_t>(m)]->text(knob, at, value, to, size) && what.format) std::snprintf(to, size, what.format, static_cast<double>(value));
            return;
        }
        if (shop && index >= l.faust && index < l.faust + faustCount) return shop->text(index - l.faust, value > 0.5f, to, size);
        if (index > l.page && index <= l.page + 8) {
            const int page = static_cast<int>(std::lround(v[static_cast<std::size_t>(l.page)]));
            const auto name = chips.tell(page * 8 + index - l.page - 1).name;
            std::snprintf(to, size, "%s", name[0] ? name.data() : "-");
            return;
        }
        std::snprintf(to, size, "%.0f", static_cast<double>(value));
    }

private:
    Scope& scopeOf(std::size_t n) { return static_cast<Scope&>(*made[static_cast<std::size_t>(sc1) + n]); }
    struct Wires {
        std::array<std::size_t, 16> to{};
        std::array<const double*, 16> from{};
        int count = 0;
    };
    void hear(const cell::MidiEvent& e)
    {
        for (int k = 0; k < runs; ++k) order[static_cast<std::size_t>(k)]->midi(e);
    }
    /// @brief Every value to its module; the modules there are, sources first; the cables between those.
    void apply()
    {
        const Layout& l = layout();
        std::array<bool, modules> here{};
        std::array<std::uint32_t, modules> wanted{};
        for (int p = 0; p < faustCount; ++p)
            for (FaustModule* f : blocks) f->want(p, v[static_cast<std::size_t>(l.faust + p)] > 0.5f);
        runs = 0;
        for (const Kind first : {audioIo, midiCv, decay, woggle, lfo, baby, envelator, adsr, vco, mixer, borg, vcf, filters, mixolator, vca, bbd, spinFv1, collide4, bxr, mult, cvMidi, scope})   // each has its inputs from this sample, where the order allows
            for (int m = 0; m < modules; ++m) {
                const std::size_t i = static_cast<std::size_t>(m);
                if (list[m].kind != first) continue;
                here[i] = v[static_cast<std::size_t>(l.of[i].at)] > 0.5f;
                if (!here[i]) {
                    if (was[i]) made[i]->clear();   // taken out: silent, and as new when it comes back
                    continue;
                }
                made[i]->set(v.data() + l.of[i].knobs, v.data() + l.of[i].settings);
                order[static_cast<std::size_t>(runs)] = made[i].get(), which[static_cast<std::size_t>(runs++)] = m;
            }
        was = here;
        for (int k = 0; k < runs; ++k) {
            const int m = which[static_cast<std::size_t>(k)];
            Module& to = *order[static_cast<std::size_t>(k)];
            Wires& w = wires[static_cast<std::size_t>(k)];
            w.count = 0, to.plugged = 0, to.in = {};
            const std::size_t ins = panelOf(list[m].kind).ins.size();
            for (std::size_t i = 0; i < ins; ++i) {
                const int code = static_cast<int>(std::lround(v[static_cast<std::size_t>(l.of[static_cast<std::size_t>(m)].jacks) + i])) - 1;
                if (code < 0) continue;
                const std::size_t from = static_cast<std::size_t>(code / outsEach), o = static_cast<std::size_t>(code % outsEach);
                if (from >= here.size() || !here[from] || o >= panelOf(list[from].kind).outs.size()) continue;
                w.to[static_cast<std::size_t>(w.count)] = i, w.from[static_cast<std::size_t>(w.count++)] = &made[from]->out[o];
                to.in[i] = made[from]->out[o];
                to.plugged |= 1u << i, wanted[from] |= 1u << o;
            }
        }
        for (std::size_t m = 0; m < made.size(); ++m) made[m]->wanted = wanted[m];
    }

    double rate = 48000.0;
    std::array<float, cell::maxParams> v{};
    std::array<int, cell::maxParams> owner{};   ///< Each value's module, -1 for the rack's own.
    spin::Shelf chips;                ///< The FV-1's programs (before the modules: they use it).
    std::array<std::unique_ptr<Module>, modules> made;
    std::vector<FaustModule*> blocks;
    std::unique_ptr<Workshop> shop;   ///< (after the modules: it is gone before them)
    std::array<Module*, modules> order{};
    std::array<int, modules> which{};
    std::array<Wires, modules> wires{};
    std::array<bool, modules> was{};
    int runs = 0, io1 = 0, bx1 = 0, sc1 = 0, dc1 = 0;
};

}  // namespace rack

namespace {
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<rack::RackCell>(); }
}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {rack::describe, make}); }
