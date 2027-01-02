// A computer's keyboard: who gets its keys, what they write, and the notes it plays.
#include "MIDI/ComputerKeys.hpp"
#include "UI/Widgets/Typing.hpp"

#include <cstdio>

constexpr int Z = 29, Q = 20, comma = 54, F1 = 58;   // USB usage numbers
static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}

int main()
{
    using namespace widgets::typing;
    std::string s = "AB";
    ck("nobody asks for keys: they are for playing", !wanted());
    append(s);
    ck("a field that asks gets them", wanted());
    give({Key::text, "c"});
    append(s);
    ck("a letter", s == "ABc");
    give({Key::text, "\xC5\xBC"});
    append(s);
    give({Key::back, {}});
    append(s);
    ck("backspace takes a letter of two bytes whole", s == "ABc");
    for (int k = 0; k < 9; ++k) give({Key::back, {}});
    append(s);
    ck("backspace in an empty field", s.empty());
    give({Key::text, "a b!\xC5\xBC_"});
    append(s, 16, capitals);
    ck("capitals only, and only what may be there", s == "A B_");
    s.clear(), give({Key::text, "Ab/!"});
    append(s, 16, letters);
    ck("small ones where they may be", s == "Ab/");
    give({Key::text, "0123456789"});
    append(s, 5, letters);
    ck("no longer than it may be", s == "Ab/01");
    give({Key::text, "x"}), give({Key::enter, {}});
    ck("ENTER is told of, after what was written", append(s) == Key::enter && s == "Ab/01x");
    give({Key::escape, {}});
    ck("so is ESC", append(s) == Key::escape);
    frame(), ck("a frame later it is still open", wanted());
    give({Key::text, "late"});
    frame();
    ck("closed: the keys play again", !wanted());
    append(s);
    ck("and what was typed at nobody is gone", s == "Ab/01x");

    ComputerKeys k;
    auto n = k.down(Z);
    ck("Z is the C at 48", n && n->on && n->note == 48);
    ck("held, it repeats nothing", !k.down(Z));
    n = k.down(Q);
    ck("Q an octave over it", n && n->note == 60);
    ck("the lower row's comma is the same C: the note stays until both are up", k.down(comma)->note == 60 && !k.up(comma));
    k.shift(1);
    n = k.up(Q);
    ck("the octave changed under a held key: the note that started ends", n && !n->on && n->note == 60);
    ck("the next one is higher", k.down(Q)->note == 72);
    for (int i = 0; i < 20; ++i) k.shift(1);
    bool within = true;
    for (int c = 0; c < 512; ++c)
        if (const auto x = k.down(c)) within = within && x->note >= 0 && x->note <= 127;
    ck("every key in MIDI's range at the top", within);
    ck("F1 is no note, and nor is its release", !k.down(F1) && !k.up(F1));
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
