// SHA-256 / HMAC / PBKDF2 against published vectors, the FLAC encoder round trip, and the loop
// recorder cutting whole loops on the transport's boundaries.
#include "LOOP/LoopRecorder.hpp"
#include "AUDIO/MasterTap.hpp"
#include "CORE/Sha256.hpp"
#include "TRANSPORT/TransportLine.hpp"

#include <sndfile.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static std::vector<float> decode(const std::vector<std::uint8_t>& flac, SF_INFO& info)
{
    const char* path = "/tmp/test_net.flac";
    FILE* f = std::fopen(path, "wb");
    std::fwrite(flac.data(), 1, flac.size(), f);
    std::fclose(f);
    info = SF_INFO{};
    SNDFILE* s = sf_open(path, SFM_READ, &info);
    std::vector<float> out;
    if (!s) return out;
    out.resize(static_cast<std::size_t>(info.frames * info.channels));
    sf_readf_float(s, out.data(), info.frames);
    sf_close(s);
    std::remove(path);
    return out;
}

static float signal(std::int64_t frame, int ch) { return 0.5f * std::sin(0.01f * static_cast<float>(frame) + static_cast<float>(ch)); }

int main()
{
    using namespace sha256;
    CHECK(hex(hash("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hex(hash("")) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hex(hash(std::string(1000, 'a'))) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
    CHECK(hex(hmac("Jefe", "what do ya want for nothing?")) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    CHECK(hex(hmac(std::string(131, '\xaa'), "Test Using Larger Than Block-Size Key - Hash Key First")) ==
          "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
    CHECK(hex(pbkdf2("password", "salt", 1)) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    CHECK(hex(pbkdf2("password", "salt", 4096)) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    CHECK(unhex("00ff10") == std::string("\x00\xff\x10", 3));

    {   // FLAC over memory, back through libsndfile
        LoopRecorder::Flac enc(48000);
        CHECK(enc.ok());
        std::vector<float> in(2 * 48000);
        for (std::int64_t i = 0; i < 48000; ++i) for (int c = 0; c < 2; ++c) in[static_cast<std::size_t>(2 * i + c)] = signal(i, c);
        for (int k = 0; k < 48000; k += 1000) enc.write(in.data() + 2 * k, 1000);
        const std::vector<std::uint8_t> bytes = enc.finish();
        CHECK(bytes.size() > 1000 && bytes.size() < in.size() * 3);
        SF_INFO info;
        const std::vector<float> out = decode(bytes, info);
        CHECK(info.frames == 48000 && info.channels == 2 && info.samplerate == 48000);
        CHECK((info.format & SF_FORMAT_TYPEMASK) == SF_FORMAT_FLAC);
        float worst = 0.0f;
        for (std::size_t i = 0; i < std::min(in.size(), out.size()); ++i) worst = std::max(worst, std::fabs(in[i] - out[i]));
        CHECK(out.size() == in.size() && worst < 1e-6f);
        std::printf("flac: %zu bytes for 1 s (%.1f : 1), worst %.2g\n", bytes.size(), 48000.0 * 2 * 3 / bytes.size(), worst);
    }

    {   // the recorder: 1 bar at 120 BPM = 96000 frames; the transport starts at frame 10000
        TransportLine line;
        TransportLine::Snapshot s;
        s.running = true; s.anchorFrame = 10000; s.anchorTick = 0.0; s.bpm = 120.0; s.rate = 48000.0;
        line.publish(s);
        MasterTap* tap = nullptr;
        LoopRecorder rec([&tap](MasterTap* t) { tap = t; }, line);
        rec.setBars(1);
        rec.setOn(true);
        CHECK(tap != nullptr);
        const std::int64_t total = 10000 + 96000 * 3 + 5000;
        std::vector<float> block(2 * 512);
        for (std::int64_t f = 0; f < total; f += 512) {
            for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) block[static_cast<std::size_t>(2 * i + c)] = signal(f + i, c);
            tap->push(block.data(), 512, f, 48000);
            if ((f / 512) % 64 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        for (int w = 0; w < 400 && rec.status().loopsDone < 2; ++w) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const LoopRecorder::Status st = rec.status();
        CHECK(st.loopsDone == 3);   // loops 0, 1, 2 (3 still recording)
        CHECK(st.dropped == 0);
        const auto last = rec.last();
        CHECK(last && last->frames == 96000 && last->bars == 1 && last->index == 2);
        if (last) {
            SF_INFO info;
            const std::vector<float> out = decode(last->flac, info);
            CHECK(info.frames == 96000);
            // loop 2 starts on frame 10000 + 2 * 96000
            const std::int64_t start = 10000 + 2 * 96000;
            float worst = 0.0f;
            for (std::int64_t i = 0; i < 96000 && static_cast<std::size_t>(2 * i + 1) < out.size(); ++i)
                for (int c = 0; c < 2; ++c) worst = std::max(worst, std::fabs(out[static_cast<std::size_t>(2 * i + c)] - signal(start + i, c)));
            CHECK(worst < 1e-6f);
            std::printf("loop: %d done, last %lld frames, %zu bytes, worst %.2g\n", st.loopsDone, static_cast<long long>(last->frames), last->flac.size(), worst);
        }
        rec.setOn(false);
        CHECK(tap == nullptr);
    }

    std::printf(failures ? "test_net: %d FAILED\n" : "test_net: all ok\n", failures);
    return failures ? 1 : 0;
}
