// The media folder's drive coming and going, with a folder that is renamed away and back; the
// kits' paths following it; and a named save that could not be written, handed back.
#include "CORE/MediaWatch.hpp"
#include "SAMPLER/SamplePacks.hpp"
#include "SESSION/SessionStore.hpp"

#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static double secondsUntil(const MediaWatch& w, MediaWatch::State s, double limit = 8.0)
{
    const auto from = Clock::now();
    const auto spent = [&] { return std::chrono::duration<double>(Clock::now() - from).count(); };
    while (w.state() != s && spent() < limit) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return w.state() == s ? spent() : -1.0;
}

static void pack(const fs::path& root, const std::string& id)
{
    fs::create_directories(root / id);
    std::ofstream(root / id / (id + ".sfz")) << "<region> sample=a.wav\n";
    std::ofstream(root / id / (id + ".sounds")) << "36\tkick\t1\n";
}

int main()
{
    char base[] = "/tmp/twonk-mediaXXXXXX";
    if (!::mkdtemp(base)) return 1;
    const fs::path root = base, drive = root / "drive", away = root / "away", sd = root / "sd";
    fs::create_directories(drive);
    {
        MediaWatch w;
        ck("nothing to watch: unknown", w.state() == MediaWatch::State::unknown);
        w.watch(drive.string());
        const double there = secondsUntil(w, MediaWatch::State::there);
        ck("there at the start: seen at once", there >= 0.0 && there < 0.5);
        fs::rename(drive, away);
        const double gone = secondsUntil(w, MediaWatch::State::gone);
        ck("gone: seen within about a second", gone >= 0.0 && gone < 1.5);
        fs::rename(away, drive);
        std::this_thread::sleep_for(std::chrono::milliseconds(1200));
        ck("back for a moment only: not there yet", w.state() == MediaWatch::State::gone);
        fs::rename(drive, away);
        std::this_thread::sleep_for(std::chrono::milliseconds(1200));
        fs::rename(away, drive);
        const double back = secondsUntil(w, MediaWatch::State::there);
        ck("back to stay: there after three looks", back > 1.5 && back < 4.0);
        w.watch((root / "never").string());
        ck("another folder, not there: gone", secondsUntil(w, MediaWatch::State::gone) >= 0.0);
        w.watch("");
        ck("none again: unknown", w.state() == MediaWatch::State::unknown);
    }
    {
        pack(drive / "packs", "tr808");
        pack(drive / "packs", "only");
        pack(drive / "drumpacks", "mine");
        pack(sd / "packs", "tr808");
        SamplePacks packs;
        packs.load((drive / "packs").string(), (drive / "drumpacks").string());
        const int kit = packs.findMachine("tr808"), only = packs.findMachine("only"), mine = packs.findMachine("mine");
        packs.follow((drive / "packs").string(), (sd / "packs").string());
        ck("kits: the SD card's copy while the drive is away",
           packs.machines()[static_cast<std::size_t>(kit)].sfzPath == (sd / "packs/tr808/tr808.sfz").string());
        ck("kits: one with no copy keeps its place",
           packs.machines()[static_cast<std::size_t>(only)].sfzPath == (drive / "packs/only/only.sfz").string() && packs.findMachine("mine") == mine);
        packs.follow((sd / "packs").string(), (drive / "packs").string());
        ck("kits: the drive's again", packs.machines()[static_cast<std::size_t>(kit)].sfzPath == (drive / "packs/tr808/tr808.sfz").string());

        SamplePacks late;   // started without the drive
        late.load((sd / "packs").string(), (sd / "drumpacks").string());
        ck("kits: the user's on the drive are added at the end", late.addUserPacks((drive / "drumpacks").string()) == 1 && late.findMachine("mine") == 1);
        ck("kits: ... once", late.addUserPacks((drive / "drumpacks").string()) == 0);
    }
    {
        SessionStore store;
        store.start(drive.string());
        fs::rename(drive, away);
        store.save("LOST", "body\n");
        store.stop();
        const auto lost = store.takeUnwritten();
        ck("a named save the drive did not take is handed back", lost.size() == 1 && lost[0].first == "LOST" && lost[0].second == "body\n");
        ck("... once", store.takeUnwritten().empty());
        store.start(sd.string());
        store.save(lost.empty() ? "NONE" : lost[0].first, "body\n");
        store.stop();
        std::string body;
        ck("... and saved in the folder that is there", SessionStore::read((sd / "sessions/LOST.gcs").string(), body) && body == "body\n");
    }
    fs::remove_all(root);
    {   // what files a pack in the pickers
        const std::filesystem::path root = std::filesystem::temp_directory_path() / ("twonk-cat-" + std::to_string(::getpid()));
        const auto pack = [&](const char* set, const std::string& id, const std::string& twonk, int sounds) {
            std::filesystem::create_directories(root / set / id);
            std::ofstream sfz(root / set / id / (id + ".sfz")), side(root / set / id / (id + ".sounds"));
            sfz << "// <twonk " << twonk << ">\n";
            for (int n = 0; n < sounds; ++n) {
                sfz << "//   <sound note=\"" << 36 + n << "\" group=\"" << (n < 15 ? "A" : n < 18 ? "B" : "C") << "\"/>\n";
                side << 36 + n << "\tsound " << n << "\t1\n";
            }
            sfz << "// </twonk>\n";
        };
        pack("packs", "tr808", "name=\"TR-808\"", 16);
        pack("packs", "osdk", "name=\"KIT\"", 3);
        pack("user", "fl-kicks", "name=\"K\" category=\"KICKS\" library=\"1\"", 20);
        pack("user", "my-kit", "name=\"M\"", 12);
        pack("user", "odd", "name=\"O\" category=\"ODD\"", 1);
        {   // a kit that marks what a tab starts with
            pack("packs", "big", "name=\"BIG\"", 0);
            std::ofstream sfz(root / "packs/big/big.sfz"), side(root / "packs/big/big.sounds");
            sfz << "// <twonk name=\"BIG\">\n";
            for (int n = 0; n < 40; ++n) {
                sfz << "//   <sound note=\"" << 36 + n << "\"" << (n % 10 == 3 ? " tab=\"1\"" : "") << "/>\n";
                side << 36 + n << "\tsound " << n << "\t1\n";
            }
            sfz << "// </twonk>\n";
        }
        SamplePacks p;
        p.load((root / "packs").string(), (root / "user").string());
        ck("the categories come in their order, an unknown one last",
           p.categories() == std::vector<std::string>{"DRUM MACHINES", "DRUM KITS", "MY PACKS", "KICKS", "ODD"});
        const int kicks = p.findMachine("fl-kicks");
        ck("a sound has its group", p.machines()[static_cast<std::size_t>(kicks)].sounds[16].group == "B");
        ck("a library lays out eight, from each of its groups", p.tabSounds(kicks) == std::vector<int>{0, 1, 2, 3, 4, 5, 15, 18});
        ck("a kit lays out whole", p.tabSounds(p.findMachine("tr808")).size() == 16 && p.tabSounds(p.findMachine("my-kit")).size() == 12);
        ck("a kit that marks some lays out those", p.tabSounds(p.findMachine("big")) == std::vector<int>{3, 13, 23, 33});
        std::filesystem::remove_all(root);
    }
    std::printf("\n%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
