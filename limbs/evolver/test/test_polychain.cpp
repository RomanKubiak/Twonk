// Taking a place in a poly chain.
//
// The rule being tested is this engine's guess at how a chain divides a chord,
// not something measured off the hardware: the units ahead take the first
// notes and this board takes the rest. What the tests pin down is that the
// guess is at least self-consistent - no note played twice, none dropped, and
// releases freeing what they should - so that when the rule is checked against
// a real chain only the rule has to change.
#include "PolyChain.hpp"

#include <cstdio>
#include <set>

using namespace evolver;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

int main()
{
    // ---- the hardware upstream gets the first note of a chord --------------
    {
        PolyChain chain;
        chain.configure(1, 4);          // one Evolver ahead, four voices here
        ck("the first note of a chord goes to the unit ahead",
           chain.assign(60, 100) == -1);
        const int second = chain.assign(64, 100);
        const int third = chain.assign(67, 100);
        ck("the second note lands on this board", second >= 0);
        ck("the third lands on a different voice", third >= 0 && third != second);
    }

    // ---- a five-note chord over one Evolver and four voices ----------------
    {
        PolyChain chain;
        chain.configure(1, 4);
        const std::uint8_t chord[] = {60, 63, 67, 70, 74};
        std::set<int> used;
        int upstream = 0;
        for (std::uint8_t n : chord) {
            const int at = chain.assign(n, 100);
            if (at < 0) upstream++;
            else used.insert(at);
        }
        std::printf("five notes: %d upstream, %zu local voices used\n", upstream, used.size());
        ck("exactly one note went upstream", upstream == 1);
        ck("the other four took four separate voices", used.size() == 4);
    }

    // ---- releases free the voice that held the note ------------------------
    {
        PolyChain chain;
        chain.configure(0, 2);          // this board is the whole chain
        const int a = chain.assign(60, 100);
        const int b = chain.assign(64, 100);
        ck("two notes, two voices", a >= 0 && b >= 0 && a != b);
        ck("releasing a note names the voice that held it", chain.release(60) == a);
        ck("releasing it again finds nothing", chain.release(60) == -1);
        ck("the freed voice is reused", chain.assign(67, 100) == a);
    }

    // ---- a velocity of zero is a release -----------------------------------
    {
        PolyChain chain;
        chain.configure(0, 2);
        const int at = chain.assign(60, 100);
        ck("note-on with velocity zero releases instead of assigning",
           chain.assign(60, 0) == at);
    }

    // ---- what gets passed down the wire ------------------------------------
    {
        ck("normal mode echoes nothing",
           !PolyChain::echoes(0x90, ChainMode::normal) &&
           !PolyChain::echoes(0xB0, ChainMode::normal));
        ck("echo-all passes a controller on",
           PolyChain::echoes(0xB0, ChainMode::echoAll));
        ck("echo-notes passes note-on and note-off",
           PolyChain::echoes(0x90, ChainMode::echoNotes) &&
           PolyChain::echoes(0x80, ChainMode::echoNotes));
        ck("echo-notes keeps controllers to itself",
           !PolyChain::echoes(0xB0, ChainMode::echoNotes));
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
