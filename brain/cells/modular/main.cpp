/// @file main.cpp
/// @brief modular: the 99€ page's rack - every module and every cable in one program, in the order of the
///        cables (Run.hpp): one costs no time, and a ring of them, feedback, one sample.
///        See scripture/brain/cells/modular.md.
#include <memory>

#include "Describe.hpp"
#include "Run.hpp"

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
            case collide4: put<Collide4>(m); break;
            case midiCv: put<MidiCv>(m); break;
            case mult: put<Mult>(m); break;
            case bxr: put<Bxr>(m); break;
            case baby: put<Baby>(m); break;
            case envelator: put<Envelator>(m); break;
            case borg: put<Borg>(m); break;
            case mixolator: put<Mixolator>(m); break;
            case woggle: put<Woggle>(m); break;
            case sequantizer: put<Sequantizer>(m); break;
            case jag: put<Jag>(m); break;
            case classic: put<ClassicVco>(m); break;
            case city: put<WaveformCity>(m); break;
            case omni: put<OmniFilter>(m); break;
            case audioIo: put<AudioIo>(m); break;
            case scope: put<Scope>(m); break;
            case spinFv1: put<Spin>(m, chips); break;
            case decay: put<Decay>(m); break;
            case cvMidi: put<CvMidi>(m); break;
            case own: put<OwnModule>(m), folders.push_back(static_cast<OwnModule*>(made[m].get())); break;
            default: put<FaustModule>(m, list[m].kind), blocks.push_back(static_cast<FaustModule*>(made[m].get())); break;
            }
        }
        // each has its inputs from this sample; in a ring of cables, and where they are free, they go in this order
        constexpr std::array ranks{audioIo, midiCv, decay, woggle, lfo, jag, baby, sequantizer, envelator, adsr, vco, classic, city, mixer, borg, vcf, filters, omni, mixolator, vca, bbd, spinFv1, collide4, bxr, own, mult, cvMidi, scope};
        static_assert(ranks.size() == static_cast<std::size_t>(kinds), "a kind the order does not have would never run");
        std::size_t at = 0;
        for (const Kind k : ranks)
            for (int m = 0; m < modules; ++m)
                if (list[m].kind == k) order[at++] = m;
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
        if (!depot) depot = std::make_unique<Depot>(folders);
    }
    void reset() override
    {
        for (auto& m : made) m->clear();
    }
    void setParams(const float* values, int count) override
    {
        std::bitset<modules> moved;   // only what has changed is told: the core's modulation moves a knob every block
        bool rack = false, cables = false;
        const Layout& l = layout();
        for (int i = 0; i < count && i < l.count; ++i) {
            const std::size_t at = static_cast<std::size_t>(i);
            if (!std::isfinite(values[i]) || v[at] == values[i]) continue;
            v[at] = values[i];
            if (const int m = owner[at]; m < 0) rack = true;
            else if (const Layout::Of& of = l.of[static_cast<std::size_t>(m)]; i == of.at || i >= of.jacks) cables = true, moved[static_cast<std::size_t>(m)] = true;
            else moved[static_cast<std::size_t>(m)] = true;
        }
        if (rack) choose();
        for (int m = 0; m < modules; ++m)
            if (moved[static_cast<std::size_t>(m)] && v[static_cast<std::size_t>(l.of[static_cast<std::size_t>(m)].at)] > 0.5f) tell(m);
        if (cables) wire();
    }
    void process(const cell::Io& io) override
    {
        const int n = static_cast<int>(std::min(io.frames, static_cast<unsigned>(cell::maxFrames)));
        for (std::size_t c = 0; c < 8; ++c) std::fill_n(io.out[c], n, 0.0f);
        for (int m = 0; m < modules; ++m)
            if (here[static_cast<std::size_t>(m)]) made[static_cast<std::size_t>(m)]->begin(io);
        for (int f = 0; f < n; f += stretch) plan.run({io.midi, io.midiCount, f, std::min(stretch, n - f)});
        for (int m = 0; m < modules; ++m) {
            if (!here[static_cast<std::size_t>(m)]) continue;
            for (unsigned e = 0; e < io.midiCount; ++e)
                if (static_cast<int>(io.midi[e].frame) >= n) made[static_cast<std::size_t>(m)]->midi(io.midi[e]);
            made[static_cast<std::size_t>(m)]->end(io);
        }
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
    bool idle() override   // no sound is asked for: what has been compiled is put in all the same, so that the panel can show it
    {
        const cell::Io none{};
        for (OwnModule* m : folders) m->begin(none);
        return false;
    }
    bool changed() override { return static_cast<int>(shop && shop->changed()) + static_cast<int>(chips.changed()) + static_cast<int>(depot && depot->changed()) > 0; }   // (all are asked)
    float stands(int index, float value) const override
    {
        const int m = index >= 0 && index < layout().count ? owner[static_cast<std::size_t>(index)] : -1;
        if (m < 0 || list[m].kind != own) return value;
        const Layout::Of& of = layout().of[static_cast<std::size_t>(m)];
        return index >= of.settings && index < of.jacks ? static_cast<const OwnModule&>(*made[static_cast<std::size_t>(m)]).stands(index - of.settings, value) : value;
    }
    int wordsWith(int index) const override   // a module's own; the FV-1's page of names; the Faust programs
    {
        const Layout& l = layout();
        if (index < 0 || index >= l.count) return 0;
        const int m = owner[static_cast<std::size_t>(index)];
        return m >= 0 ? 2 + m : index >= l.page ? 1 : 0;
    }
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
            if (list[m].kind == own && !knob && at < 2) {   // the folder's name; how it is with it
                const Depot::Words w = depot ? depot->tell(static_cast<int>(std::lround(v[static_cast<std::size_t>(of.settings)]))) : Depot::Words{};
                std::snprintf(to, size, "%s", at == 0 ? (w.name[0] ? w.name.data() : "-") : w.state[0] ? w.state.data() : "-");
                return;
            }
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
    template <class T, class... A>
    void put(std::size_t m, A&&... a) { made[m] = std::make_unique<T>(std::forward<A>(a)...), goes[m] = &go<T>; }
    /// @brief A module's knobs and settings to it.
    void tell(int m)
    {
        const Layout::Of& of = layout().of[static_cast<std::size_t>(m)];
        made[static_cast<std::size_t>(m)]->set(v.data() + of.knobs, v.data() + of.settings);
    }
    /// @brief The rack's own values: whose of the Faust programs play.
    void choose()
    {
        for (int p = 0; p < faustCount; ++p)
            for (FaustModule* f : blocks) f->want(p, v[static_cast<std::size_t>(layout().faust + p)] > 0.5f);
    }
    void apply()
    {
        choose();
        for (int m = 0; m < modules; ++m)
            if (v[static_cast<std::size_t>(layout().of[static_cast<std::size_t>(m)].at)] > 0.5f) tell(m);
        wire();
    }
    /// @brief The modules there are, in the order of their cables, and what each hears.
    void wire()
    {
        const Layout& l = layout();
        std::array<bool, modules> was = here;
        for (std::size_t m = 0; m < made.size(); ++m) {
            here[m] = v[static_cast<std::size_t>(l.of[m].at)] > 0.5f;
            if (was[m] && !here[m]) made[m]->clear();   // taken out: silent, and as new when it comes back
            made[m]->plugged = 0, made[m]->wanted = 0, made[m]->in = {};
        }
        const auto each = [&](int m, const auto& with) {   // its cables: into input i, out of from's output o
            const std::size_t ins = panelOf(list[m].kind).ins.size();
            for (std::size_t i = 0; i < ins; ++i) {
                const int code = static_cast<int>(std::lround(v[static_cast<std::size_t>(l.of[static_cast<std::size_t>(m)].jacks) + i])) - 1;
                if (code < 0) continue;
                const std::size_t from = static_cast<std::size_t>(code / outsEach), o = static_cast<std::size_t>(code % outsEach);
                if (from < here.size() && here[from] && o < panelOf(list[from].kind).outs.size()) with(i, from, o);
            }
        };
        std::array<std::bitset<modules>, modules> hears{};
        for (int m = 0; m < modules; ++m)
            if (here[static_cast<std::size_t>(m)])
                each(m, [&](std::size_t i, std::size_t from, std::size_t o) {
                    made[static_cast<std::size_t>(m)]->plugged |= 1u << i, made[from]->wanted |= 1u << o;
                    made[static_cast<std::size_t>(m)]->in[i] = made[from]->out[o];
                    if (from != static_cast<std::size_t>(io1) && m != io1) hears[static_cast<std::size_t>(m)][from] = true;
                });
        std::array<int, modules> way{};
        std::array<bool, modules> ring{};
        const int count = sort(hears, here, order, way, ring);
        plan.nodeCount = plan.stepCount = 0;
        const auto add = [&](int m, Go g, bool with) {
            Node& n = plan.nodes[static_cast<std::size_t>(plan.nodeCount)];
            n.module = made[static_cast<std::size_t>(m)].get(), n.go = g, n.kept = &(*kept)[static_cast<std::size_t>(m)], n.feedCount = n.goesCount = 0;
            for (std::size_t o = 0; o < outsEach; ++o)
                if (n.module->wanted >> o & 1u) n.goes[static_cast<std::size_t>(n.goesCount++)] = static_cast<std::uint8_t>(o);
            if (with) ++plan.steps[static_cast<std::size_t>(plan.stepCount - 1)].count;
            else plan.steps[static_cast<std::size_t>(plan.stepCount++)] = {plan.nodeCount, 1};
            place[static_cast<std::size_t>(m)] = plan.stepCount - 1;
            ++plan.nodeCount;
            return &n;
        };
        const auto feed = [&](int m, Node& n) {
            each(m, [&](std::size_t i, std::size_t from, std::size_t o) {
                const bool same = static_cast<int>(from) != io1 && m != io1 && place[from] == place[static_cast<std::size_t>(m)];
                n.feeds[static_cast<std::size_t>(n.feedCount++)] = {same ? &made[from]->out[o] : (*kept)[from][o].data(), same ? 0 : 1, static_cast<int>(i)};
            });
        };
        // AUDIO I/O's sides: what comes in before all else, what goes out after it
        const bool io = here[static_cast<std::size_t>(io1)];
        if (io) add(io1, &go<AudioIo, &AudioIo::come>, false);
        for (int k = 0; k < count; ++k)
            if (way[static_cast<std::size_t>(k)] != io1) add(way[static_cast<std::size_t>(k)], goes[static_cast<std::size_t>(way[static_cast<std::size_t>(k)])], ring[static_cast<std::size_t>(k)]);
        for (int k = 0, at = io ? 1 : 0; k < count; ++k)
            if (way[static_cast<std::size_t>(k)] != io1) feed(way[static_cast<std::size_t>(k)], plan.nodes[static_cast<std::size_t>(at++)]);
        if (io) {
            Node* n = add(io1, &go<AudioIo, &AudioIo::leave>, false);
            n->goesCount = 0, feed(io1, *n);
        }
    }

    double rate = 48000.0;
    std::array<float, cell::maxParams> v{};
    std::array<int, cell::maxParams> owner{};   ///< Each value's module, -1 for the rack's own.
    spin::Shelf chips;                ///< The FV-1's programs (before the modules: they use it).
    std::array<std::unique_ptr<Module>, modules> made;
    std::vector<FaustModule*> blocks;
    std::unique_ptr<Workshop> shop;   ///< (after the modules: it is gone before them)
    std::vector<OwnModule*> folders;
    std::unique_ptr<Depot> depot;     ///< (as the workshop)
    std::array<Go, modules> goes{};
    std::unique_ptr<std::array<Kept, modules>> kept = std::make_unique<std::array<Kept, modules>>();   ///< Every output's last stretch.
    std::array<int, modules> order{}, place{};   ///< The modules by their kinds' ranks; each one's step.
    std::array<bool, modules> here{};
    Plan plan;
    int io1 = 0, bx1 = 0, sc1 = 0, dc1 = 0;
};

}  // namespace rack

namespace {
std::unique_ptr<cell::Processor> make(int) { return std::make_unique<rack::RackCell>(); }
}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {rack::describe, make}); }
