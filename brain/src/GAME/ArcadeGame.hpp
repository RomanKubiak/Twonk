#pragma once

#include "ArcadeSynth.hpp"

#include <cstdint>
#include <string>
#include <vector>

/// @file ArcadeGame.hpp
/// @brief NEON SIEGE, the strip's game: warheads fall on six cities, three batteries fire back.
///
/// A touch sends an interceptor from the nearest battery with any left to the spot, where it
/// bursts into a ball of fire for a second; whatever flies into the ball goes off too, in a
/// smaller one (a chain, its points multiplied). A wave's warheads come down in salvos, faster
/// wave by wave; from the second some split in the air, from the third bombers cross and drop
/// more, from the fifth some swerve around fire. A warhead that lands takes the city or the
/// battery it aimed at. The wave over, what is left of the ammunition and the cities pays a
/// bonus, and every 10000 points a city is rebuilt. The last city gone, the game is.
///
/// The world: 100 units high (y down, the ground at Game::ground), as wide as the screen makes it.
/// The game knows nothing of the screen or of sound: it says what it wants heard, in Game::Cue.
namespace arcade {

/// @brief The mods: chosen before a game, they change its rules (and its score).
enum Mod : unsigned {
    bigBlast = 1u << 0,   ///< BIG BLAST: half again the fireball (score x0.75)
    rapid = 1u << 1,      ///< RAPID FIRE: interceptors twice as fast (score x0.75)
    slowSky = 1u << 2,    ///< SLOW SKY: the warheads at 60 % (score x0.5)
    hardcore = 1u << 3,   ///< HARDCORE: warheads half again as fast, 7 rounds a battery (score x2)
    inKey = 1u << 4,      ///< IN KEY: every blast a note of a scale, higher up the sky
};
constexpr int modCount = 5;   ///< bits of @ref Mod
const char* modName(int m);   ///< of bit @p m (0..4), as its button shows it

/// @brief The game's world and its rules, moved on by @ref update. The screen's thread only.
///
/// Places and sizes are in the world's units, y down; speeds in units a second; times in seconds.
class Game {
public:
    static constexpr float height = 100.0f;   ///< the world's, top of the sky to under the ground
    static constexpr float ground = 92.0f;   ///< the y of the ground line
    /// @brief Cities, batteries, and a battery's rounds at a wave's start (HARDCORE: 7).
    static constexpr int cityCount = 6, batteryCount = 3, ammoPerBattery = 10;
    /// @brief Before a game, in a wave, counting a wave's bonus, after the last city.
    enum class Phase { title, playing, bonus, over };

    /// @brief A city: its middle, and whether it stands.
    struct City { float x = 0.0f; bool alive = true; };
    /// @brief A battery: its middle, the rounds left, and whether it stands (each wave rebuilds it).
    struct Battery { float x = 0.0f; int ammo = 0; bool alive = true; };
    /// @brief A warhead on its way down.
    struct Warhead {
        /// Where it began (its trail does), where it is, where it is aimed.
        float sx = 0, sy = 0, x = 0, y = 0, tx = 0, ty = 0, speed = 0;
        float splitAt = -1.0f;   ///< the y it splits at, or never (< 0)
        bool smart = false;   ///< it swerves around fire
        bool alive = true;   ///< false: gone at the end of this update
    };
    /// @brief An interceptor: where it began, where it is, where it bursts, its speed.
    struct Shot { float sx = 0, sy = 0, x = 0, y = 0, tx = 0, ty = 0, speed = 0; };
    /// @brief A ball of fire: it grows for 0.35 s, stands, and shrinks to nothing.
    struct Blast {
        /// Its middle, its largest radius, its age.
        float x = 0, y = 0, max = 0, t = 0;
        int chain = 0;   ///< blasts before it in its chain; what it hits pays @c chain + 1 times
        bool hostile = false;   ///< a warhead landing: it hurts nothing in the sky
        float radius() const;   ///< now
        bool done() const { return t >= duration; }   ///< burnt out
        static constexpr float duration = 1.1f;   ///< seconds
    };
    /// @brief A bomber crossing: where it is, its speed (negative: to the left), the time to its next warhead.
    struct Bomber { float x = 0, y = 0, vx = 0, drop = 0; bool alive = true; };
    /// @brief A spark, falling: where it is, its speed, the time it has left; its colour 0 for a hit on us, else 1..4.
    struct Spark { float x = 0, y = 0, vx = 0, vy = 0, life = 0; int colour = 0; };
    /// @brief A text over the sky, rising: its middle, the time it has left.
    struct Popup { float x = 0, y = 0, life = 0; std::string text; };
    /// @brief A sound the game wants played: where (x 0..1 across, y 0..1 down), its pitch (a ratio) and
    ///        its level (1 as the sound is set).
    struct Cue { Sound sound = Sound::blast; float x = 0.5f, y = 0.5f, pitch = 1.0f, gain = 1.0f; };

    /// @brief At the title. The same @p seed gives the same random numbers (0 is taken as 1).
    explicit Game(std::uint32_t seed = 1);
    /// @brief The world's width, from the screen's shape (at least 120).
    void setWidth(float w);
    float width() const { return w; }   ///< as @ref setWidth took it
    /// @brief A new game with mods @p mods (Mod bits).
    void start(unsigned mods);
    /// @brief Back to the title.
    void quit();
    /// @brief The world @p dt seconds on (clamped to a tenth).
    void update(float dt);
    /// @brief A touch at @p x, @p y: an interceptor there. @return whether one went.
    bool fire(float x, float y);
    /// @brief The sounds asked for since the last call.
    std::vector<Cue> takeCues();

    Phase phase() const { return state; }   ///< where the game is
    unsigned mods() const { return modBits; }   ///< the game's Mod bits
    long score() const { return points; }   ///< this game's, or the last one's
    long best() const { return hiScore; }   ///< the highest since the program started; it is not saved
    int wave() const { return waveNumber; }   ///< from 1; 0 before the first game
    int multiplier() const;               ///< @brief The wave's points multiplier, 1 .. 6.
    float shake() const { return shaking; }   ///< @brief 0..1: a city just went (the screen jumps).
    float flash() const { return flashing; }  ///< @brief 0..1: a wave just began.
    float time() const { return clock; }   ///< seconds the world has run, for what blinks
    int bonusAmmo() const { return countedAmmo; }   ///< @brief The bonus being counted: the rounds so far.
    int bonusCities() const { return countedCities; }   ///< @brief ... and the cities.
    int citiesLeft() const;   ///< standing

    /// @name What there is to draw
    /// Valid until the next call that changes the game.
    /// @{
    const std::vector<City>& cities() const { return cityList; }   ///< all six, the fallen too
    const std::vector<Battery>& batteries() const { return batteryList; }   ///< all three, left to right
    const std::vector<Warhead>& warheads() const { return warheadList; }   ///< in the air
    const std::vector<Shot>& shots() const { return shotList; }   ///< the interceptors in the air
    const std::vector<Blast>& blasts() const { return blastList; }   ///< burning
    const std::vector<Bomber>& bombers() const { return bomberList; }   ///< crossing
    const std::vector<Spark>& sparks() const { return sparkList; }   ///< at most 400
    const std::vector<Popup>& popups() const { return popupList; }   ///< the oldest first
    /// @}

private:
    float random();   ///< 0..1
    void layout();
    void beginWave();
    void launch(float sx, float sy, bool fromBomber);
    void explode(float x, float y, float max, int chain, bool hostile);
    void land(Warhead& h);
    void award(long base, float x, float y, int chain);
    void sparks(float x, float y, int n, int colour, float speed);
    void cue(Sound s, float x, float y, float gain = 1.0f);
    float speedScale() const;
    float scoreScale() const;

    std::uint32_t seed;
    float w = 160.0f;
    Phase state = Phase::title;
    unsigned modBits = 0;
    long points = 0, hiScore = 0, nextCity = 10000;
    int waveNumber = 0;
    int toLaunch = 0;           ///< warheads of the wave still to come down
    float salvoIn = 0.0f, bomberIn = 0.0f, bonusIn = 0.0f, overIn = -1.0f;
    float shaking = 0.0f, flashing = 0.0f, clock = 0.0f;
    int countedAmmo = 0, countedCities = 0;
    int spareCities = 0;        ///< earned (every 10000), built at the next wave
    bool counted = false;       ///< the bonus counted, the next wave waiting
    std::vector<City> cityList;
    std::vector<Battery> batteryList;
    std::vector<Warhead> warheadList;
    std::vector<Shot> shotList;
    std::vector<Blast> blastList;
    std::vector<Bomber> bomberList;
    std::vector<Spark> sparkList;
    std::vector<Popup> popupList;
    std::vector<Cue> cues;
};

}  // namespace arcade
