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
/// The world: 100 units high (y down, the ground at @ref ground), as wide as the screen makes it.
/// The game knows nothing of the screen or of sound: it says what it wants heard, in @ref sounds.
namespace arcade {

/// @brief The mods: chosen before a game, they change its rules (and its score).
enum Mod : unsigned {
    bigBlast = 1u << 0,   ///< BIG BLAST: half again the fireball (score x0.75)
    rapid = 1u << 1,      ///< RAPID FIRE: interceptors twice as fast (score x0.75)
    slowSky = 1u << 2,    ///< SLOW SKY: the warheads at 60 % (score x0.5)
    hardcore = 1u << 3,   ///< HARDCORE: warheads half again as fast, 7 rounds a battery (score x2)
    inKey = 1u << 4,      ///< IN KEY: every blast a note of a scale, higher up the sky
};
constexpr int modCount = 5;
const char* modName(int m);

class Game {
public:
    static constexpr float height = 100.0f;
    static constexpr float ground = 92.0f;
    static constexpr int cityCount = 6, batteryCount = 3, ammoPerBattery = 10;
    enum class Phase { title, playing, bonus, over };

    struct City { float x = 0.0f; bool alive = true; };
    struct Battery { float x = 0.0f; int ammo = 0; bool alive = true; };
    struct Warhead {
        float sx = 0, sy = 0, x = 0, y = 0, tx = 0, ty = 0, speed = 0;
        float splitAt = -1.0f;   ///< the height it splits at, or never (< 0)
        bool smart = false;
        bool alive = true;
    };
    struct Shot { float sx = 0, sy = 0, x = 0, y = 0, tx = 0, ty = 0, speed = 0; };
    struct Blast {
        float x = 0, y = 0, max = 0, t = 0;
        int chain = 0;
        bool hostile = false;   ///< a warhead landing: it hurts nothing in the sky
        float radius() const;
        bool done() const { return t >= duration; }
        static constexpr float duration = 1.1f;
    };
    struct Bomber { float x = 0, y = 0, vx = 0, drop = 0; bool alive = true; };
    struct Spark { float x = 0, y = 0, vx = 0, vy = 0, life = 0; int colour = 0; };
    struct Popup { float x = 0, y = 0, life = 0; std::string text; };
    /// @brief A sound the game wants played: where (x 0..1 across, y 0..1 down) and its pitch.
    struct Cue { Sound sound = Sound::blast; float x = 0.5f, y = 0.5f, pitch = 1.0f, gain = 1.0f; };

    explicit Game(std::uint32_t seed = 1);
    /// @brief The world's width, from the screen's shape (at least 120).
    void setWidth(float w);
    float width() const { return w; }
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

    Phase phase() const { return state; }
    unsigned mods() const { return modBits; }
    long score() const { return points; }
    long best() const { return hiScore; }
    int wave() const { return waveNumber; }
    int multiplier() const;               ///< @brief The wave's points multiplier, 1 .. 6.
    float shake() const { return shaking; }   ///< @brief 0..1: a city just went (the screen jumps).
    float flash() const { return flashing; }  ///< @brief 0..1: a wave just began.
    float time() const { return clock; }
    /// @brief The bonus being counted: rounds and cities so far.
    int bonusAmmo() const { return countedAmmo; }
    int bonusCities() const { return countedCities; }
    int citiesLeft() const;

    const std::vector<City>& cities() const { return cityList; }
    const std::vector<Battery>& batteries() const { return batteryList; }
    const std::vector<Warhead>& warheads() const { return warheadList; }
    const std::vector<Shot>& shots() const { return shotList; }
    const std::vector<Blast>& blasts() const { return blastList; }
    const std::vector<Bomber>& bombers() const { return bomberList; }
    const std::vector<Spark>& sparks() const { return sparkList; }
    const std::vector<Popup>& popups() const { return popupList; }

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
