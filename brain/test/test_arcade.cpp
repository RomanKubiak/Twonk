// The strip's GAME: its sound effects synth and NEON SIEGE's rules.

#include "GAME/ArcadeGame.hpp"
#include "GAME/ArcadeSynth.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

/// @brief Sound @p s as it comes, for up to @p seconds: its peak; @p rest whether it ended.
float sound(arcade::Synth& synth, arcade::Sound s, float seconds, bool& ended, bool& finite)
{
    arcade::Hit h;
    h.sound = s;
    h.values = arcade::defaults(s);
    synth.play(h);
    std::vector<float> l(256), r(256);
    float peak = 0.0f;
    finite = true;
    ended = false;
    for (int b = 0; b < static_cast<int>(seconds * 48000.0f / 256.0f); ++b) {
        if (!synth.render(l.data(), r.data(), 256)) {
            ended = b > 0;
            break;
        }
        for (int i = 0; i < 256; ++i) {
            if (!std::isfinite(l[static_cast<std::size_t>(i)]) || !std::isfinite(r[static_cast<std::size_t>(i)])) finite = false;
            peak = std::max(peak, std::max(std::fabs(l[static_cast<std::size_t>(i)]), std::fabs(r[static_cast<std::size_t>(i)])));
        }
    }
    return peak;
}

/// @brief A player: an interceptor where the lowest warhead will be in a moment.
void play(arcade::Game& game, float dt, float& cooldown)
{
    cooldown -= dt;
    if (cooldown > 0.0f || game.warheads().empty()) return;
    const arcade::Game::Warhead* low = &game.warheads().front();
    for (const auto& h : game.warheads())
        if (h.y > low->y) low = &h;
    const float dx = low->tx - low->x, dy = low->ty - low->y, d = std::sqrt(dx * dx + dy * dy);
    const float lead = std::min(d, low->speed * 0.6f);
    game.fire(low->x + dx / d * lead, low->y + dy / d * lead);
    cooldown = 0.45f;
}

}  // namespace

int main()
{
    // every sound, as the factory has it: heard, finite, rounded off, and it ends
    arcade::Synth synth;
    synth.setSampleRate(48000.0f);
    for (int s = 0; s < arcade::soundCount; ++s) {
        bool ended = false, finite = true;
        const float peak = sound(synth, static_cast<arcade::Sound>(s), 12.0f, ended, finite);
        std::printf("arcade: %-9s peak %.2f%s\n", arcade::soundName(static_cast<arcade::Sound>(s)), static_cast<double>(peak), ended ? "" : " (still on)");
        CHECK(finite);
        CHECK(peak > 0.02f && peak <= 1.0f);
        CHECK(ended);
    }
    // the knobs' words
    CHECK(arcade::text(arcade::cPitch, 0.0f) == "30 Hz");
    CHECK(arcade::text(arcade::cWave, 1.0f) == "NOISE");
    CHECK(arcade::text(arcade::cRepeat, 0.0f) == "OFF");
    // a full queue drops, never blocks; silence stops everything
    {
        arcade::Hit h;
        h.values = arcade::defaults(arcade::Sound::over);
        int queued = 0;
        for (int i = 0; i < 100; ++i) queued += synth.play(h) ? 1 : 0;
        CHECK(queued == 64);
        std::vector<float> l(256), r(256);
        CHECK(synth.render(l.data(), r.data(), 256));
        CHECK(synth.sounding() == arcade::Synth::voices);   // the oldest gave way
        synth.silence();
        CHECK(!synth.render(l.data(), r.data(), 256));
        CHECK(synth.sounding() == 0);
    }

    // nobody playing: the cities fall, the game ends, it asked to be heard
    {
        arcade::Game game(7);
        game.setWidth(400.0f);
        game.start(0);
        CHECK(game.phase() == arcade::Game::Phase::playing && game.wave() == 1 && game.citiesLeft() == 6);
        int cues = 0;
        bool over = false;
        for (int i = 0; i < 30 * 600 && !over; ++i) {
            game.update(1.0f / 30.0f);
            cues += static_cast<int>(game.takeCues().size());
            over = game.phase() == arcade::Game::Phase::over;
        }
        std::printf("arcade: unplayed, over at wave %d, %d sounds asked for\n", game.wave(), cues);
        CHECK(over);
        CHECK(game.citiesLeft() == 0);
        CHECK(cues > 10);
        CHECK(game.score() < 1000);   // only the bonus for rounds never fired
    }
    // a player: waves cleared, points, the bonus paid, rounds spent and given back
    bool sawSplit = false;
    for (unsigned mods : {0u, static_cast<unsigned>(arcade::bigBlast | arcade::rapid), static_cast<unsigned>(arcade::hardcore | arcade::inKey)}) {
        arcade::Game game(11);
        game.setWidth(400.0f);
        game.start(mods);
        float cooldown = 0.0f;
        int bonusSeen = 0, wave = 1;
        bool sawBomber = false;
        for (int i = 0; i < 30 * 400 && game.phase() != arcade::Game::Phase::over && game.wave() < 6; ++i) {
            game.update(1.0f / 30.0f);
            play(game, 1.0f / 30.0f, cooldown);
            if (game.phase() == arcade::Game::Phase::bonus && game.wave() == wave) ++bonusSeen, ++wave;
            for (const auto& c : game.takeCues()) sawSplit = sawSplit || c.sound == arcade::Sound::split;
            sawBomber = sawBomber || !game.bombers().empty();
        }
        std::printf("arcade: mods %u played to wave %d, score %ld, %d cities, %d bonuses, split %d, bombers %d\n", mods, game.wave(),
                    game.score(), game.citiesLeft(), bonusSeen, sawSplit ? 1 : 0, sawBomber ? 1 : 0);
        CHECK(game.wave() >= 3);
        CHECK(game.score() > 500);
        CHECK(bonusSeen >= 2);
        CHECK(sawBomber);
        CHECK(game.best() >= game.score());
    }
    CHECK(sawSplit);
    // a touch: the nearest battery with rounds fires, none left: nothing (and the click)
    {
        arcade::Game game(3);
        game.setWidth(300.0f);
        game.start(0);
        const int before = game.batteries()[0].ammo;
        CHECK(game.fire(10.0f, 40.0f));
        CHECK(game.batteries()[0].ammo == before - 1);
        CHECK(game.shots().size() == 1);
        for (int i = 0; i < 40; ++i) game.fire(150.0f, 40.0f);
        CHECK(!game.fire(150.0f, 40.0f));
        bool click = false;
        for (const auto& c : game.takeCues()) click = click || c.sound == arcade::Sound::empty;
        CHECK(click);
        game.quit();
        CHECK(game.phase() == arcade::Game::Phase::title && !game.fire(10.0f, 10.0f));
    }

    if (failures == 0) std::printf("test_arcade: all passed\n");
    return failures == 0 ? 0 : 1;
}
