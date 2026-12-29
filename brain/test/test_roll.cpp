// The piano roll's tools, the parameters its notes hold and the sounds they start.
#include "ROLL/NoteLinks.hpp"
#include "ROLL/NoteSampler.hpp"
#include "CORE/Parameters.hpp"
#include "ROLL/RollTools.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-72s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

using namespace rolltools;
constexpr int F = SynthPattern::fine;

static Notes row(std::initializer_list<int> at, int span = F, int velocity = 100)
{
    Notes out;
    for (const int a : at) {
        Note n;
        n.id = static_cast<std::uint32_t>(out.size() + 1), n.at = a, n.span = span, n.velocity = velocity;
        out.push_back(n);
    }
    return out;
}
static Ids all(const Notes& notes)
{
    Ids out;
    for (const Note& n : notes) out.push_back(n.id);
    return out;
}

int main()
{
    {
        const Notes in = row({10, F - 20, 2 * F + 40, 3 * F + 60});
        Quantize q;
        Notes out = quantize(in, all(in), q);
        ck("QUANTIZE: onto the steps", out[0].at == 0 && out[1].at == F && out[2].at == 2 * F && out[3].at == 4 * F);
        q.strength = 0.5f;
        ck("... half the way", quantize(in, all(in), q)[0].at == 5);
        q.strength = 1.0f, q.swing = 75;
        ck("... swung: every other line later", quantize(in, all(in), q)[1].at == F + F / 2 && quantize(in, all(in), q)[2].at == 2 * F);
        q.swing = 50, q.ends = true;
        out = quantize(row({0}, F * 2 + 30), {1}, q);
        ck("... the ends too", out[0].span == 2 * F);
        ck("... only what is chosen", quantize(in, {1}, q)[1].at == in[1].at);
    }
    {
        const Notes in = row({0, F, 2 * F, 3 * F, 4 * F, 5 * F, 6 * F, 7 * F});
        Humanize h;
        const Notes a = humanize(in, all(in), h), b = humanize(in, all(in), h);
        int moved = 0;
        bool near = true;
        for (std::size_t i = 0; i < in.size(); ++i) moved += a[i].at != in[i].at, near = near && std::abs(a[i].at - in[i].at) < F / 4 && std::abs(a[i].velocity - 100) < 25;
        ck("HUMANIZE: uneven, a little, and the same for the same dice", moved >= 5 && near && a == b);
        h.seed = 2;
        ck("... other dice, another unevenness", !(humanize(in, all(in), h) == a));
    }
    {
        const Notes in = row({0, F, 2 * F, 3 * F});
        const Notes out = feel(in, all(in), Feel{}, 6);   // MPC 58
        ck("GROOVE, FEEL: accents, and the off steps late", out[0].velocity > out[1].velocity && out[1].at > F && out[2].at == 2 * F);
    }
    {
        Notes in = row({0, 0, 0});
        in[0].pitch = 48, in[1].pitch = 55, in[2].pitch = 63;
        in[2].setEvent("midi:bend", 0.7f);
        Generate g;
        int made = 0;
        const Notes out = generate(in, all(in), g, 0, 32 * F, 6, made);
        std::set<int> pitches, steps;
        bool inside = true;
        for (const Note& n : out) pitches.insert(n.pitch), steps.insert(n.start()), inside = inside && n.at >= 0 && n.start() < 32 && n.id == 0;
        ck("GROOVE, NEW PART: half the steps of two bars, from the notes chosen", made == 16 && out.size() == 16 && steps.size() == 16 && inside && pitches.size() == 3 && *pitches.begin() == 48 && *pitches.rbegin() == 63);
        g.order = Generate::chord;
        generate(in, all(in), g, 0, 16 * F, 6, made);
        ck("... as chords", made == 24);
        g.density = 1.0f, g.order = Generate::up, g.vary = 0.0f;
        const Notes up = generate(in, all(in), g, 0, 16 * F, 6, made);
        ck("... every step, up and round", made == 16 && up[0].pitch == 48 && up[1].pitch == 55 && up[2].pitch == 63 && up[3].pitch == 48);
        ck("... nothing chosen: nothing made", generate(in, {}, g, 0, 16 * F, 6, made) == in && made == 0);
    }
    {
        Notes in = row({F}, 4 * F);
        in[0].sound.source = SynthPattern::Sound::loop;
        Chop c;
        int made = 0;
        Notes out = chop(in, {1}, c, made);
        ck("CHOP: four equal parts with gaps", made == 4 && out.size() == 4 && out[0].at == F && out[3].at == 4 * F && out[1].span == static_cast<int>(std::lround(F * 0.8)));
        c.climb = 2, c.ramp = -1.0f, c.walk = true;
        out = chop(in, {1}, c, made);
        ck("... climbing, dying away, its sound going on", out[3].pitch == 66 && out[0].velocity == 100 && out[3].velocity < 10 && std::fabs(out[2].sound.start - 0.5f) < 1e-4f);
        c = {};
        c.parts = 8, c.speed = 1.0f;
        out = chop(in, {1}, c, made);
        ck("... faster and faster, to the note's end", out[1].at - out[0].at > 3 * (out[7].at - out[6].at) && out[7].finish() <= in[0].finish());
        c.speed = 0.0f, c.parts = 16, c.preset = 2, c.thin = 0.6f;
        chop(in, {1}, c, made);
        ck("... with a groove, its soft parts left out", made > 3 && made < 13);
        in[0].span = 8, c = {};
        c.parts = 32;
        chop(in, {1}, c, made);
        ck("... no shorter than a note may be", made == 2);
    }
    {
        Notes in = row({0, 0, 2 * F, 5 * F}, F / 2);
        const Notes out = legato(in, all(in), 8 * F);
        ck("LEGATO: up to the next, a chord together, the last to the end", out[0].span == 2 * F && out[1].span == 2 * F && out[2].span == 3 * F && out[3].span == 3 * F);
    }
    {   // a parameter held by notes
        Parameters params;
        Parameter& p = params.add("x.cut", "Cut", ParamKind::real, 0.0f, 10.0f, 0.1f, 2.0f, ParamRole::none, 0);
        NoteLinks links(params);
        links.hold(1, "x.cut", 0.8f, 1000);
        links.letGo(1, 3000);
        links.run(500);
        ck("a note's event waits for its frame", p.value() == 2.0f && !links.standing("x.cut"));
        links.run(1000);
        ck("... holds, and the session still sees where it stood", std::fabs(p.value() - 8.0f) < 1e-4f && links.standing("x.cut").value_or(-1.0f) == 2.0f);
        links.hold(2, "x.cut", 0.3f, 2000);
        links.letGo(2, 4000);
        links.run(2000);
        links.run(3000);
        ck("two notes: the later one has it", std::fabs(p.value() - 3.0f) < 1e-4f);
        links.run(4000);
        ck("... then it is back", p.value() == 2.0f && !links.standing("x.cut"));
        links.hold(3, "x.cut", 0.9f, 5000), links.run(5000);
        links.hold(4, "x.cut", 0.1f, 5100), links.run(5100);
        links.letGo(4, 0);
        ck("the later one ends first: the earlier one's again", std::fabs(p.value() - 9.0f) < 1e-4f);
        p.set(5.0f);
        links.letGo(3, 0);
        ck("turned by hand meanwhile, it stays there", p.value() == 5.0f);
        links.hold(5, "x.cut", 0.9f, 1), links.hold(6, "gone", 0.9f, 1), links.run(1);
        links.clear();
        ck("stopped, all is given back", p.value() == 5.0f);
    }
    {   // a sound
        NoteSampler s;
        const auto audio = std::make_shared<std::vector<float>>(4800, 1.0f);
        NoteSampler::Start v;
        v.left = v.right = audio->data(), v.frames = 4800;
        v.key = 7, v.frame = 100, v.rack = 2, v.gain = 0.5f, v.release = 0.01f;
        std::vector<float> l(4096), r(4096);
        std::uint64_t at = 0;
        const auto block = [&](int rack) {
            std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            s.begin(at, 48000.0);
            const bool any = s.render(rack, l.data(), r.data(), 4096);
            return any;
        };
        s.start(v, audio);
        ck("a sound: not on another rack's strip", !block(1));
        const bool any = s.render(2, l.data(), r.data(), 4096);
        ck("... from its frame, through the attack, at its level", any && l[99] == 0.0f && l[100] > 0.0f && l[100] < 0.1f && std::fabs(l[2000] - 0.5f) < 1e-3f);
        at += 4096;
        block(2);
        ck("... to its end, without a click", l[803] < 0.1f && l[820] == 0.0f);
        s.poll();
        ck("... and its audio is let go", !s.playing(7) && audio.use_count() == 1);
        v.key = 8, v.frame = at += 4096, v.around = true;
        s.start(v, audio);
        s.stop(8, at + 1000);
        block(2);
        ck("round and round until it is let go, then its release", l[900] > 0.4f && l[1100] < 0.4f && l[1100] > 0.0f && l[3000] == 0.0f);
        s.poll();
        for (std::uint64_t k = 0; k < 40; ++k) v.key = 100 + k, v.frame = at, s.start(v, audio);
        at += 4096;
        block(2);
        s.poll();
        int on = 0;
        for (std::uint64_t k = 0; k < 40; ++k) on += s.playing(100 + k);
        ck("more than it has voices for: the first ones give way", on == NoteSampler::maxVoices && s.playing(139) && !s.playing(100));
        s.stopAll();
        at += 4096, block(2), at += 4096, block(2), s.poll();
        ck("STOP ends them all", audio.use_count() == 1);
    }
    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
