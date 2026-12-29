// The looper: what it hears, what a grab takes, and that a loop plays in step with the clock.
#include "LOOP/LoopFiles.hpp"
#include "LOOP/Looper.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <cstdio>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

int main()
{
    constexpr unsigned rate = 48000, block = 256;
    constexpr double bpm = 120.0;                  // a beat is 24000 frames
    Looper looper;
    looper.prepare(rate);
    looper.setTransport(true, bpm);

    // the input: a ramp that counts frames, so a frame tells where in time it came from
    std::vector<float> left(block), right(block), out(block * 2, 0.0f), dryLeft(block), dryRight(block);
    long frame = 0;
    const auto run = [&](long frames) {
        for (long done = 0; done < frames; done += block) {
            for (unsigned i = 0; i < block; ++i) {
                // a sawtooth one beat long, at its bottom on the clock's beats (which start after the first block)
                left[i] = static_cast<float>((frame + i + 24000 - block) % 24000) / 24000.0f;
                right[i] = -left[i];
            }
            for (unsigned i = 0; i < block; ++i) {   // the output: the sawtooth at half
                out[i * 2] = left[i] * 0.5f;
                out[i * 2 + 1] = right[i] * 0.5f;
            }
            for (unsigned i = 0; i < block; ++i) dryLeft[i] = left[i] * 0.25f, dryRight[i] = right[i] * 0.25f;   // before its effects: a quarter
            looper.capture(left.data(), right.data(), dryLeft.data(), dryRight.data(), out.data(), block, 2);
            looper.endBlock(block);
            frame += block;
        }
    };

    run(block);                                    // the clock starts on the first block
    run(24000 * 4 + 6000);                         // four beats and a quarter more
    ck("the clock counts beats at the tempo", std::fabs(looper.beatNow() - 4.25) < 0.02);

    // a grab of two beats, to the last whole beat: it should start and end on a beat
    ck("a grab of two beats is taken", looper.grab(2.0, 1.0));
    const Looper::LoopPtr pending = looper.pending();
    ck("it is two beats long", pending && std::abs(static_cast<long>(pending->frames()) - 48000) <= 1);
    ck("it starts on a beat (the sawtooth at its bottom)", pending && pending->left[0] < 0.02f);
    ck("its right channel came too", pending && std::fabs(pending->right[100] + pending->left[100]) < 1e-6f);

    // the output, grabbed while the input is the source: the same span, from the other tape
    ck("a grab of the output is taken", looper.grab(2.0, 1.0, true));
    const Looper::LoopPtr fromOut = looper.pending();
    ck("it is the output (the sawtooth at half)",
       fromOut && pending && std::fabs(fromOut->left[1000] - pending->left[1000] * 0.5f) < 1e-6f);

    // the input before its effects: GRAB DRY, the same span from the dry tape
    ck("a grab of the dry input is taken", looper.grab(2.0, 1.0, false, true));
    const Looper::LoopPtr dry = looper.pending();
    ck("it is the input before its effects (the sawtooth at a quarter)",
       dry && pending && dry->frames() == pending->frames() && std::fabs(dry->left[1000] - pending->left[1000] * 0.25f) < 1e-6f
           && std::fabs(dry->right[1000] - pending->right[1000] * 0.25f) < 1e-6f);
    looper.setPending(pending);

    // into a rack, playing: it should play the sawtooth back in step with the beat
    const int rack = looper.addRack();
    ck("a rack is made", rack == 0 && looper.rackActive(0));
    ck("the grab lands in it", looper.commit(rack) == 0 && looper.loops(rack).size() == 1);
    looper.setPlaying(rack, 0, true);
    std::vector<float> l(block), r(block);
    ck("a playing loop renders", looper.render(rack, l.data(), r.data(), block));
    const double beat = looper.beatNow();
    const float expected = static_cast<float>(beat - std::floor(beat));   // where the sawtooth is at this beat
    ck("and plays at the transport's phase", std::fabs(l[0] - expected) < 0.01f);

    // paused, it is silent; the rack with nothing playing says so
    looper.setPlaying(rack, 0, false);
    ck("a paused loop is silent", !looper.render(rack, l.data(), r.data(), block) && l[10] == 0.0f);

    // a grab longer than has been heard is refused, rather than half filled
    ck("a grab longer than heard is refused", !looper.grab(64.0, 1.0));

    // --- the cassette and PITCH, on a fresh looper fed a sine loop ------------------------------
    {
        Looper lp;
        lp.prepare(rate);
        lp.setTransport(true, bpm);
        // a 1 kHz sine, 4 beats (2 s), in a rack
        auto loop = std::make_shared<Looper::Loop>();
        const std::size_t n = 96000;
        loop->left.resize(n), loop->right.resize(n);
        for (std::size_t i = 0; i < n; ++i) loop->left[i] = loop->right[i] = 0.5f * std::sin(6.283185307f * 1000.0f * static_cast<float>(i) / rate);
        loop->beats = 4.0;
        lp.setPending(loop);
        const int r = lp.addRack();
        lp.commit(r);
        std::vector<float> l(block), rr(block);
        // render the rack for `frames`, with the clock moving on; the samples back
        const auto play = [&](long frames) {
            std::vector<float> got;
            for (long done = 0; done < frames; done += block) {
                lp.render(r, l.data(), rr.data(), block);
                got.insert(got.end(), l.begin(), l.end());
                lp.endBlock(block);
            }
            return got;
        };
        // the pitch over each window, from its rising zero crossings timed between samples:
        // (crossings - 1) cycles between the first and the last
        const auto pitchTrack = [&](const std::vector<float>& v, std::size_t from, std::size_t win, std::vector<double>& out) {
            for (std::size_t s = from; s + win < v.size(); s += win) {
                double first = -1.0, last = -1.0;
                int crossings = 0;
                for (std::size_t i = s + 1; i < s + win; ++i)
                    if (v[i - 1] < 0.0f && v[i] >= 0.0f) {
                        const double t = static_cast<double>(i - 1) + static_cast<double>(-v[i - 1] / (v[i] - v[i - 1]));
                        if (first < 0.0) first = t;
                        last = t;
                        ++crossings;
                    }
                if (crossings > 2) out.push_back(static_cast<double>(crossings - 1) * rate / (last - first));
            }
        };
        play(block);   // the clock starts
        lp.setPlaying(r, 0, true);
        // DIGITAL: steady 1 kHz
        std::vector<double> dig;
        pitchTrack(play(48000), 0, 4800, dig);
        double lo = 1e9, hi = 0;
        for (double f : dig) lo = std::min(lo, f), hi = std::max(hi, f);
        std::printf("digital: %.2f .. %.2f Hz\n", lo, hi);
        ck("digital: the loop plays at its pitch, steadily", lo > 999.5 && hi < 1000.5);

        // CASSETTE (HOME C90): the pitch wavers, around the same centre
        loop->tape->mode.store(static_cast<int>(Looper::Playback::cassette));
        Looper::applyPreset(*loop->tape, 3);   // WORN OUT: the waver plain to measure
        loop->tape->hiss.store(0.0f), loop->tape->dropouts.store(0.0f);
        play(48000);   // its wind-up (it starts from rest)
        std::vector<double> tape;
        pitchTrack(play(48000 * 4), 0, 4800, tape);
        lo = 1e9, hi = 0;
        double mean = 0;
        for (double f : tape) lo = std::min(lo, f), hi = std::max(hi, f), mean += f;
        mean /= static_cast<double>(tape.size());
        std::printf("cassette: %.1f .. %.1f Hz, mean %.1f\n", lo, hi, mean);
        ck("cassette: the pitch wavers (wow and flutter)", hi - lo > 4.0);
        ck("...around the loop's own pitch, not off it", std::fabs(mean - 1000.0) < 3.0);
        ck("...and the tape keeps time: no lag left after the wind-up", std::fabs(loop->tapeState.lag) < 2.0);
        ck("the reels' speed is up to full", loop->tape->shownSpeed.load() > 0.99f);

        // PAUSE: it winds down - a little more sound, falling, then silence
        lp.setPlaying(r, 0, false);
        const std::vector<float> stop = play(48000);
        float early = 0, late = 0;
        for (std::size_t i = 0; i < 4800; ++i) early = std::max(early, std::fabs(stop[i]));
        for (std::size_t i = 38400; i < 48000; ++i) late = std::max(late, std::fabs(stop[i]));
        ck("PAUSE on a cassette: it winds down rather than cutting off", early > 0.1f);
        ck("...and is silent once stopped", late < 1e-6f && loop->tape->shownSpeed.load() == 0.0f);
        // PLAY again: it spins up and lands back on the beat
        lp.setPlaying(r, 0, true);
        play(48000 * 3);
        ck("PLAY: spun up, and back in step with the transport", std::fabs(loop->tapeState.lag) < 2.0 && loop->tapeState.speed > 0.99);

        // PITCH (the MT4X's), on the digital playback: +10 % is 1100 Hz, -10 % 900
        loop->tape->mode.store(static_cast<int>(Looper::Playback::digital));
        loop->tape->varispeed.store(0.1f);
        std::vector<double> up;
        pitchTrack(play(48000), 2400, 4800, up);
        loop->tape->varispeed.store(-0.1f);
        std::vector<double> down;
        pitchTrack(play(48000), 2400, 4800, down);
        double upMean = 0, downMean = 0;
        for (double f : up) upMean += f;
        for (double f : down) downMean += f;
        upMean /= static_cast<double>(up.size()), downMean /= static_cast<double>(down.size());
        std::printf("PITCH +10%%: %.1f Hz, -10%%: %.1f Hz\n", upMean, downMean);
        ck("PITCH +10 %: the loop plays 10 % faster, pitch with it", std::fabs(upMean - 1100.0) < 2.0);
        ck("PITCH -10 %: 10 % slower", std::fabs(downMean - 900.0) < 2.0);
        // a change carries on from where the loop was: no jump in the waveform at the switch
        loop->tape->varispeed.store(0.05f);
        lp.render(r, l.data(), rr.data(), block);
        lp.endBlock(block);
        float worst = 0;
        for (unsigned i = 1; i < block; ++i) worst = std::max(worst, std::fabs(l[i] - l[i - 1]));
        ck("a PITCH change carries on smoothly (no jump in the loop)", worst < 0.08f);
    }

    // --- rhythm: the hits found where they are, snapping, the grid ----------------------------
    {
        // four bars of clicks: a decaying 2 kHz burst at known frames, uneven, over quiet noise
        const std::vector<std::size_t> at = {12000, 30000, 42000, 60000, 66000, 90000, 108000, 126000};
        std::vector<float> l(144000, 0.0f), r;
        std::uint32_t seed = 1;
        for (float& v : l) { seed = seed * 1664525u + 1013904223u; v = 0.002f * static_cast<float>(static_cast<std::int32_t>(seed)) / 2147483648.0f; }
        for (std::size_t p : at)
            for (std::size_t i = 0; i < 6000; ++i)
                l[p + i] += 0.8f * std::exp(-static_cast<float>(i) / 900.0f) * std::sin(6.283185f * 2000.0f * static_cast<float>(i) / rate);
        r = l;
        const auto found = loopfiles::onsets(l, r, rate, 0.5f);
        bool all = found.size() == at.size();
        for (std::size_t k = 0; all && k < at.size(); ++k)
            all = found[k] + 96 >= at[k] && found[k] <= at[k] + 8;   // at the attack: up to 2 ms early (a zero crossing), never late
        std::printf("hits: %zu found, first at %zu (was %zu)\n", found.size(), found.empty() ? 0 : found[0], at[0]);
        ck("every hit is found, at its attack", all);
        ck("quiet noise alone finds nothing", loopfiles::onsets(std::vector<float>(48000, 0.001f), std::vector<float>(48000, 0.001f), rate, 0.5f).empty());
        ck("a selection snaps to the nearest hit within reach", loopfiles::snap(found, 29500, 2000) == found[1] && loopfiles::snap(found, 20000, 2000) == 20000);
        Looper::Loop g;
        g.left.assign(96000, 0.0f), g.right = g.left, g.beats = 4.0;
        const auto beats = loopfiles::grid(g, 1.0), sixteenths = loopfiles::grid(g, 0.25);
        ck("the grid: a marker every beat (3 inside four beats), every sixteenth (15)", beats.size() == 3 && beats[0] == 24000 && sixteenths.size() == 15);
    }

    // --- files: a WAV round trip, other formats and rates, a rack saved and loaded --------------
    {
        const std::string dir = "/tmp/twonk-test-loopfiles";
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        std::vector<float> l(4800), r(4800);
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = 0.5f * std::sin(0.01f * i), r[i] = -l[i];
        ck("a loop is written as a WAV", loopfiles::writeWav(dir + "/a.wav", rate, l, r));
        std::vector<float> l2, r2;
        std::string error;
        ck("and read back sample for sample", loopfiles::readWav(dir + "/a.wav", rate, l2, r2, error) && l2 == l && r2 == r);
        // a 16-bit mono file at 44.1 kHz: doubled to both sides, resampled to 48 kHz
        {
            std::FILE* f = std::fopen((dir + "/b.wav").c_str(), "wb");
            const std::uint32_t frames = 44100, bytes = frames * 2;
            const auto u32 = [&](std::uint32_t v) { std::fwrite(&v, 4, 1, f); };
            const auto u16 = [&](std::uint16_t v) { std::fwrite(&v, 2, 1, f); };
            std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
            u32(16); u16(1); u16(1); u32(44100); u32(88200); u16(2); u16(16);
            std::fwrite("data", 1, 4, f); u32(bytes);
            for (std::uint32_t i = 0; i < frames; ++i) u16(static_cast<std::uint16_t>(static_cast<std::int16_t>(16000.0 * std::sin(6.283185307 * 441.0 * i / 44100.0))));
            std::fclose(f);
        }
        ck("a 16-bit mono 44.1 kHz WAV reads", loopfiles::readWav(dir + "/b.wav", rate, l2, r2, error));
        ck("...resampled to 48 kHz (a second is 48000 frames)", std::abs(static_cast<long>(l2.size()) - 48000) <= 1);
        int crossings = 0;
        for (std::size_t i = 1000; i < 47000; ++i) crossings += l2[i - 1] < 0.0f && l2[i] >= 0.0f;
        ck("...its 441 Hz still 441 Hz, on both sides", std::abs(crossings - 441 * 46000 / 48000) <= 2 && r2 == l2);
        // a loop from a file: two seconds at 120 BPM is four beats
        std::vector<float> two(96000, 0.1f);
        loopfiles::writeWav(dir + "/c.wav", rate, two, two);
        Looper::LoopPtr loaded = loopfiles::loadLoop(dir + "/c.wav", rate, 120.0, error);
        ck("a loaded loop's beats come from its length at the tempo", loaded && loaded->beats == 4.0 && loaded->name == "c");
        ck("the files in the folder are listed", loopfiles::audioFiles(dir).size() == 3);
        ck("a file that is not a WAV is refused", !loopfiles::readWav(dir + "/../twonk-test-loopfiles", rate, l2, r2, error));
        // a rack: two loops, one a cassette slice in place, saved and loaded
        auto a = std::make_shared<Looper::Loop>(), b = std::make_shared<Looper::Loop>();
        a->left = l, a->right = r, a->beats = 0.1, a->name = "LOOP 1", a->playing = true;
        b->left = l, b->right = r, b->beats = 0.1, b->period = 4.0, b->start = 1.5, b->name = "LOOP 1.2";
        b->tape->mode.store(static_cast<int>(Looper::Playback::cassette)), b->tape->wow.store(0.8f), b->tape->varispeed.store(-0.05f);
        const std::string rackDir = dir + "/racks/rack1-x";
        ck("a rack is saved", loopfiles::saveRack({a, b}, rackDir, rate, error));
        const auto back = loopfiles::loadRack(rackDir, rate, error);
        ck("and loaded: its loops, audio and all", back.size() == 2 && back[0]->left == l && back[1]->right == r && back[0]->name == "LOOP 1");
        ck("...with their place, playing state, tape and pitch",
           back.size() == 2 && back[0]->playing && !back[1]->playing && back[1]->period == 4.0 && back[1]->start == 1.5 && back[1]->cassette() &&
               std::fabs(back[1]->tape->wow.load() - 0.8f) < 1e-6f && std::fabs(back[1]->tape->varispeed.load() + 0.05f) < 1e-6f);
        ck("saved racks are listed", loopfiles::savedRacks(dir + "/racks").size() == 1);
    }

    // --- slices in place: together they play the loop, each only in its window -----------------
    {
        Looper lp;
        lp.prepare(rate);
        lp.setTransport(true, bpm);
        const std::size_t n = 96000;   // four beats
        std::vector<float> src(n);
        for (std::size_t i = 0; i < n; ++i) src[i] = 0.3f * std::sin(0.002f * static_cast<float>(i)) + 0.2f * std::sin(0.031f * static_cast<float>(i));
        const auto make = [&](std::size_t from, std::size_t to, double period, double start) {
            auto p = std::make_shared<Looper::Loop>();
            p->left.assign(src.begin() + static_cast<long>(from), src.begin() + static_cast<long>(to));
            p->right = p->left;
            p->beats = 4.0 * static_cast<double>(to - from) / n, p->period = period, p->start = start, p->playing = true;
            return p;
        };
        const int whole = lp.addRack(), sliced = lp.addRack();
        lp.add(whole, make(0, n, 0.0, 0.0));
        lp.add(sliced, make(0, 30000, 4.0, 0.0));
        lp.add(sliced, make(30000, 70000, 4.0, 4.0 * 30000 / n));
        lp.add(sliced, make(70000, n, 4.0, 4.0 * 70000 / n));
        std::vector<float> a(block), ar(block), b(block), br(block);
        float worst = 0.0f;
        lp.endBlock(block);
        for (int k = 0; k < 800; ++k) {   // a bit over four beats
            lp.render(whole, a.data(), ar.data(), block);
            lp.render(sliced, b.data(), br.data(), block);
            for (unsigned i = 0; i < block; ++i)
                if (std::fabs(a[i] - b[i]) > worst) {
                    worst = std::fabs(a[i] - b[i]);
                    if (worst > 0.002f) std::printf("  differs at beat %.5f (+%u): whole %.4f sliced %.4f\n", lp.beatNow(), i, static_cast<double>(a[i]), static_cast<double>(b[i]));
                }
            lp.endBlock(block);
        }
        std::printf("slices vs the whole loop: worst difference %.5f\n", static_cast<double>(worst));
        ck("slices in place, all playing, sound as the loop they were cut from", worst < 0.002f);
        lp.setPlaying(sliced, 1, false);   // the middle one paused: silence in its window only
        float inside = 0.0f, outside = 0.0f;
        for (int k = 0; k < 400; ++k) {
            lp.render(sliced, b.data(), br.data(), block);
            const double at = lp.beatNow();
            const double local = std::fmod(at, 4.0);
            float peak = 0.0f;
            for (unsigned i = 0; i < block; ++i) peak = std::max(peak, std::fabs(b[i]));
            if (local > 1.4 && local < 2.8) inside = std::max(inside, peak);
            if (local > 3.2 && local < 3.9) outside = std::max(outside, peak);
            lp.endBlock(block);
        }
        ck("a paused slice drops out in its window only, the rest still playing", inside < 1e-6f && outside > 0.1f);
    }

    // --- PLAY in time: a loop waits for the next bar; an insert is heard on its loop only -------
    {
        Looper lp;
        lp.prepare(rate);
        lp.setTransport(true, bpm);
        auto one = std::make_shared<Looper::Loop>();
        one->left.assign(96000, 0.5f), one->right = one->left, one->beats = 4.0;
        const int r = lp.addRack();
        lp.add(r, one);
        std::vector<float> l(block), rr(block);
        lp.endBlock(block);
        for (int k = 0; k < 60; ++k) lp.render(r, l.data(), rr.data(), block), lp.endBlock(block);   // into the first bar
        const double pressedAt = lp.beatNow();
        lp.setPlaying(r, 0, true, 4.0);   // SYNC BAR
        double firstSound = -1.0;
        for (int k = 0; k < 600 && firstSound < 0.0; ++k) {
            const double at = lp.beatNow();
            lp.render(r, l.data(), rr.data(), block);
            for (unsigned i = 0; i < block && firstSound < 0.0; ++i)
                if (l[i] != 0.0f) firstSound = at + static_cast<double>(i) * bpm / 60.0 / rate;
            lp.endBlock(block);
        }
        std::printf("pressed at beat %.3f, heard from beat %.4f\n", pressedAt, firstSound);
        ck("PLAY waits for the next bar and starts on it", pressedAt > 0.1 && std::fabs(firstSound - 4.0) < 0.001);
        ck("...and is no longer waiting then", !lp.waiting(r, 0));

        struct Half : LoopInsert {
            void process(float* left, float* right, unsigned int frames) override { for (unsigned i = 0; i < frames; ++i) left[i] *= 0.5f, right[i] *= 0.25f; }
        };
        lp.setInsert(lp.loops(r)[0], std::make_shared<Half>());
        lp.render(r, l.data(), rr.data(), block);
        lp.endBlock(block);
        ck("a loop plays through its insert (the editor's effect, heard live)", std::fabs(l[10] - 0.25f) < 1e-6f && std::fabs(rr[10] - 0.125f) < 1e-6f);
        lp.setInsert(nullptr, nullptr);
        lp.render(r, l.data(), rr.data(), block);
        ck("...and without it once it is taken away", std::fabs(l[10] - 0.5f) < 1e-6f);
    }

    // --- the tape rendered into a loop of its own (SEND WITH TAPE)
    {
        Looper::Loop src;
        src.left.resize(96000);
        for (std::size_t i = 0; i < src.left.size(); ++i) src.left[i] = 0.4f * std::sin(6.283185f * 440.0f * static_cast<float>(i) / rate);
        src.right = src.left;
        src.beats = 4.0;
        src.name = "LOOP 3";
        Looper::applyPreset(*src.tape, 1);   // HOME C90: wow, flutter, hiss
        const Looper::LoopPtr out = Looper::renderTape(src, rate);
        bool finite = true;
        float peak = 0.0f;
        double diff = 0.0;
        for (std::size_t i = 0; i < out->left.size(); ++i) {
            finite = finite && std::isfinite(out->left[i]);
            peak = std::max(peak, std::fabs(out->left[i]));
            diff += std::fabs(out->left[i] - src.left[i]);
        }
        ck("the tape renders into a loop as long as the loop, bounded", out->frames() == src.frames() && finite && peak > 0.1f && peak < 1.2f);
        ck("...coloured by the tape (not the loop as it was)", diff / static_cast<double>(out->frames()) > 0.01);
        ck("...named for it, played as recorded", out->name == "LOOP 3 TAPE" && !out->cassette() && out->beats == 4.0);
        src.tape->varispeed.store(-0.05f);   // PITCH down 5 %: it takes longer
        ck("...at its PITCH (5 % down: 5 % longer)", std::abs(static_cast<long>(Looper::renderTape(src, rate)->frames()) - static_cast<long>(96000 / 0.95)) <= 2);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
