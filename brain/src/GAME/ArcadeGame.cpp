#include "ArcadeGame.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file ArcadeGame.cpp
/// @brief NEON SIEGE's rules (ArcadeGame.hpp).

namespace arcade {

namespace {
const char* const modNames[modCount] = {"BIG BLAST", "RAPID FIRE", "SLOW SKY", "HARDCORE", "IN KEY"};
// IN KEY: a minor pentatonic, two octaves, up the sky
constexpr int scale[10] = {0, 3, 5, 7, 10, 12, 15, 17, 19, 22};
constexpr float batteryHill = 4.0f;   ///< a battery sits on a hill this high
}  // namespace

const char* modName(int m) { return modNames[std::clamp(m, 0, modCount - 1)]; }

float Game::Blast::radius() const
{
    if (t < 0.35f) return max * t / 0.35f;
    if (t < 0.6f) return max;
    return std::max(0.0f, max * (1.0f - (t - 0.6f) / 0.5f));
}

Game::Game(std::uint32_t s) : seed(s ? s : 1u) { layout(); }

float Game::random()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed % 1000003u) / 1000003.0f;
}

void Game::setWidth(float width)
{
    const float before = w;
    w = std::max(120.0f, width);
    if (std::fabs(before - w) < 0.01f) return;
    // everything keeps its place across the screen
    const float k = w / before;
    for (City& c : cityList) c.x *= k;
    for (Battery& b : batteryList) b.x *= k;
    for (Warhead& h : warheadList) h.sx *= k, h.x *= k, h.tx *= k;
    for (Shot& s : shotList) s.sx *= k, s.x *= k, s.tx *= k;
    for (Blast& b : blastList) b.x *= k;
    for (Bomber& b : bomberList) b.x *= k, b.vx *= k;
}

void Game::layout()
{
    static constexpr float cityAt[cityCount] = {0.19f, 0.29f, 0.39f, 0.61f, 0.71f, 0.81f};
    static constexpr float batteryAt[batteryCount] = {0.07f, 0.5f, 0.93f};
    cityList.assign(cityCount, City{});
    for (int i = 0; i < cityCount; ++i) cityList[static_cast<std::size_t>(i)].x = cityAt[i] * w;
    batteryList.assign(batteryCount, Battery{});
    for (int i = 0; i < batteryCount; ++i) batteryList[static_cast<std::size_t>(i)].x = batteryAt[i] * w;
}

void Game::start(unsigned m)
{
    modBits = m;
    points = 0;
    nextCity = 10000;
    spareCities = 0;
    waveNumber = 0;
    overIn = -1.0f;
    layout();
    warheadList.clear();
    shotList.clear();
    blastList.clear();
    bomberList.clear();
    popupList.clear();
    beginWave();
}

void Game::quit()
{
    state = Phase::title;
    warheadList.clear();
    shotList.clear();
    bomberList.clear();
}

int Game::multiplier() const { return std::clamp((waveNumber + 1) / 2, 1, 6); }

int Game::citiesLeft() const
{
    return static_cast<int>(std::count_if(cityList.begin(), cityList.end(), [](const City& c) { return c.alive; }));
}

float Game::speedScale() const { return ((modBits & slowSky) ? 0.6f : 1.0f) * ((modBits & hardcore) ? 1.5f : 1.0f); }

float Game::scoreScale() const
{
    float k = 1.0f;
    if (modBits & bigBlast) k *= 0.75f;
    if (modBits & rapid) k *= 0.75f;
    if (modBits & slowSky) k *= 0.5f;
    if (modBits & hardcore) k *= 2.0f;
    return k;
}

void Game::beginWave()
{
    ++waveNumber;
    state = Phase::playing;
    toLaunch = std::min(40, 8 + 3 * waveNumber);
    for (Battery& b : batteryList) {
        b.alive = true;
        b.ammo = (modBits & hardcore) ? 7 : ammoPerBattery;
    }
    for (City& c : cityList)
        if (!c.alive && spareCities > 0) c.alive = true, --spareCities;
    salvoIn = 1.5f;
    bomberIn = 5.0f + 4.0f * random();
    counted = false;
    flashing = 1.0f;
    cue(Sound::wave, 0.5f * w, 40.0f);
}

void Game::cue(Sound s, float x, float y, float gain)
{
    Cue c;
    c.sound = s;
    c.x = std::clamp(x / w, 0.0f, 1.0f);
    c.y = std::clamp(y / height, 0.0f, 1.0f);
    c.gain = gain;
    c.pitch = 0.92f + 0.16f * random();
    if ((modBits & inKey) && (s == Sound::blast || s == Sound::launch)) {
        const int degree = std::clamp(static_cast<int>((1.0f - y / ground) * 10.0f), 0, 9);
        c.pitch = std::exp2(static_cast<float>(scale[degree] - 12) / 12.0f);
    }
    if (cues.size() < 64) cues.push_back(c);
}

std::vector<Game::Cue> Game::takeCues()
{
    std::vector<Cue> out;
    out.swap(cues);
    return out;
}

void Game::launch(float sx, float sy, bool fromBomber)
{
    if (toLaunch <= 0) return;
    --toLaunch;
    Warhead h;
    h.sx = h.x = sx;
    h.sy = h.y = sy;
    // its aim: a city (two in three) or a battery, standing or not
    if (random() < 0.67f) {
        h.tx = cityList[static_cast<std::size_t>(random() * cityCount) % cityCount].x;
        h.ty = ground;
    } else {
        h.tx = batteryList[static_cast<std::size_t>(random() * batteryCount) % batteryCount].x;
        h.ty = ground - batteryHill;
    }
    h.speed = std::min(28.0f, 7.0f + 1.5f * static_cast<float>(waveNumber)) * speedScale() * (fromBomber ? 0.8f : 1.0f);
    if (waveNumber >= 2 && !fromBomber && random() < std::min(0.35f, 0.08f * static_cast<float>(waveNumber)))
        h.splitAt = 25.0f + random() * 30.0f;
    h.smart = waveNumber >= 5 && random() < 0.12f;
    warheadList.push_back(h);
    if (random() < 0.5f) cue(Sound::incoming, sx, sy, 0.7f);
}

void Game::explode(float x, float y, float max, int chain, bool hostile)
{
    Blast b;
    b.x = x;
    b.y = y;
    b.max = max;
    b.chain = chain;
    b.hostile = hostile;
    blastList.push_back(b);
    cue(Sound::blast, x, y, chain > 0 ? 0.75f : 1.0f);
    sparks(x, y, chain > 0 ? 8 : 14, hostile ? 0 : chain % 4 + 1, hostile ? 30.0f : 40.0f);
}

void Game::sparks(float x, float y, int n, int colour, float speed)
{
    for (int i = 0; i < n && sparkList.size() < 400; ++i) {
        const float a = random() * 6.2831853f, v = speed * (0.3f + 0.7f * random());
        sparkList.push_back({x, y, std::cos(a) * v, std::sin(a) * v - 10.0f, 0.5f + 0.6f * random(), colour});
    }
}

void Game::award(long base, float x, float y, int chain)
{
    const long gained = static_cast<long>(static_cast<float>(base * multiplier() * (chain + 1)) * scoreScale());
    points += gained;
    hiScore = std::max(hiScore, points);
    while (points >= nextCity) {
        nextCity += 10000;
        ++spareCities;
        popupList.push_back({0.5f * w, 50.0f, 2.0f, "BONUS CITY"});
    }
    char t[32];
    if (chain > 0) std::snprintf(t, sizeof t, "%ld x%d", gained, chain + 1);
    else std::snprintf(t, sizeof t, "%ld", gained);
    popupList.push_back({x, y, 0.9f, t});
}

void Game::land(Warhead& h)
{
    h.alive = false;
    explode(h.tx, h.ty, 7.0f, 0, true);
    for (City& c : cityList)
        if (c.alive && std::fabs(c.x - h.tx) < 7.0f && h.ty >= ground - 0.5f) {
            c.alive = false;
            shaking = 1.0f;
            cue(Sound::cityLost, c.x, ground);
            sparks(c.x, ground - 2.0f, 30, 0, 50.0f);
        }
    for (Battery& b : batteryList)
        if (b.alive && std::fabs(b.x - h.tx) < 7.0f && h.ty < ground - 0.5f) {
            b.alive = false;
            b.ammo = 0;
            shaking = std::max(shaking, 0.6f);
            sparks(b.x, ground - batteryHill, 20, 0, 40.0f);
        }
}

bool Game::fire(float x, float y)
{
    if (state != Phase::playing) return false;
    if (y > ground - 8.0f) y = ground - 8.0f;   // not into the ground
    x = std::clamp(x, 0.0f, w);
    Battery* from = nullptr;
    for (Battery& b : batteryList)
        if (b.alive && b.ammo > 0 && (!from || std::fabs(b.x - x) < std::fabs(from->x - x))) from = &b;
    if (!from) {
        cue(Sound::empty, x, y);
        return false;
    }
    --from->ammo;
    Shot s;
    s.sx = s.x = from->x;
    s.sy = s.y = ground - batteryHill - 4.5f;
    s.tx = x;
    s.ty = y;
    s.speed = (modBits & rapid) ? 240.0f : 130.0f;
    shotList.push_back(s);
    cue(Sound::launch, from->x, y);
    return true;
}

void Game::update(float dt)
{
    dt = std::clamp(dt, 0.0f, 0.1f);
    clock += dt;
    shaking = std::max(0.0f, shaking - dt * 1.8f);
    flashing = std::max(0.0f, flashing - dt * 1.5f);
    const float blastMax = (modBits & bigBlast) ? 13.5f : 9.0f, chainMax = (modBits & bigBlast) ? 9.0f : 6.0f;

    // the sky's things move only in a game; the fire and the sparks always
    if (state == Phase::playing) {
        // the salvos
        if (toLaunch > 0 && (salvoIn -= dt) <= 0.0f) {
            const int n = std::min(toLaunch, 2 + static_cast<int>(random() * 3.0f) + waveNumber / 4);
            for (int i = 0; i < n; ++i) launch(random() * w, 0.0f, false);
            salvoIn = std::max(0.7f, 3.0f - 0.18f * static_cast<float>(waveNumber)) * (0.7f + 0.6f * random());
        }
        // the bombers, from the third wave
        if (waveNumber >= 3 && toLaunch > 0 && (bomberIn -= dt) <= 0.0f) {
            Bomber b;
            const bool fromLeft = random() < 0.5f;
            b.x = fromLeft ? -6.0f : w + 6.0f;
            b.y = 22.0f + random() * 18.0f;
            b.vx = (fromLeft ? 1.0f : -1.0f) * (12.0f + static_cast<float>(waveNumber)) * speedScale();
            b.drop = 1.0f + random() * 1.5f;
            bomberList.push_back(b);
            bomberIn = 7.0f + random() * 6.0f;
        }
        for (Bomber& b : bomberList) {
            b.x += b.vx * dt;
            if ((b.drop -= dt) <= 0.0f && b.x > 4.0f && b.x < w - 4.0f) {
                launch(b.x, b.y + 2.0f, true);
                b.drop = 1.5f + random() * 2.0f;
            }
            if (b.x < -10.0f || b.x > w + 10.0f) b.alive = false;
        }
        // the interceptors: a burst where they were sent
        for (Shot& s : shotList) {
            const float dx = s.tx - s.x, dy = s.ty - s.y, d = std::sqrt(dx * dx + dy * dy), step = s.speed * dt;
            if (d <= step) {
                s.x = s.tx, s.y = s.ty, s.speed = -1.0f;
                explode(s.tx, s.ty, blastMax, 0, false);
            } else {
                s.x += dx / d * step;
                s.y += dy / d * step;
            }
        }
        shotList.erase(std::remove_if(shotList.begin(), shotList.end(), [](const Shot& s) { return s.speed < 0.0f; }), shotList.end());
        // the warheads: down to their aim; some split, some swerve
        std::vector<Warhead> born;
        for (Warhead& h : warheadList) {
            if (!h.alive) continue;
            if (h.smart)
                for (const Blast& b : blastList)
                    if (!b.hostile && b.y > h.y && std::fabs(b.x - h.x) < b.radius() + 10.0f && b.y - h.y < 25.0f)
                        h.x = std::clamp(h.x + (h.x < b.x ? -1.0f : 1.0f) * h.speed * 1.3f * dt, 0.0f, w);
            const float dx = h.tx - h.x, dy = h.ty - h.y, d = std::sqrt(dx * dx + dy * dy), step = h.speed * dt;
            if (d <= step) {
                h.x = h.tx, h.y = h.ty;
                land(h);
                continue;
            }
            h.x += dx / d * step;
            h.y += dy / d * step;
            if (h.splitAt > 0.0f && h.y >= h.splitAt) {
                h.splitAt = -1.0f;
                const int n = 1 + static_cast<int>(random() * 2.0f);
                for (int i = 0; i < n; ++i) {
                    Warhead c = h;
                    c.sx = h.x, c.sy = h.y;
                    if (random() < 0.67f) c.tx = cityList[static_cast<std::size_t>(random() * cityCount) % cityCount].x, c.ty = ground;
                    else c.tx = batteryList[static_cast<std::size_t>(random() * batteryCount) % batteryCount].x, c.ty = ground - batteryHill;
                    born.push_back(c);
                }
                cue(Sound::split, h.x, h.y);
            }
        }
        warheadList.insert(warheadList.end(), born.begin(), born.end());
    }

    // the fire: whatever flies into a ball of it goes off too
    std::vector<Blast> chained;
    for (Blast& b : blastList) {
        b.t += dt;
        if (b.hostile || b.done()) continue;
        const float r = b.radius();
        for (Warhead& h : warheadList)
            if (h.alive && (h.x - b.x) * (h.x - b.x) + (h.y - b.y) * (h.y - b.y) < r * r) {
                h.alive = false;
                award(25, h.x, h.y, b.chain);
                Blast c;
                c.x = h.x, c.y = h.y, c.max = chainMax, c.chain = b.chain + 1;
                chained.push_back(c);
            }
        for (Bomber& m : bomberList)
            if (m.alive && (m.x - b.x) * (m.x - b.x) + (m.y - b.y) * (m.y - b.y) < (r + 2.0f) * (r + 2.0f)) {
                m.alive = false;
                award(100, m.x, m.y, b.chain);
                Blast c;
                c.x = m.x, c.y = m.y, c.max = blastMax, c.chain = b.chain + 1;
                chained.push_back(c);
            }
    }
    for (const Blast& c : chained) explode(c.x, c.y, c.max, c.chain, false);
    blastList.erase(std::remove_if(blastList.begin(), blastList.end(), [](const Blast& b) { return b.done(); }), blastList.end());
    warheadList.erase(std::remove_if(warheadList.begin(), warheadList.end(), [](const Warhead& h) { return !h.alive; }), warheadList.end());
    bomberList.erase(std::remove_if(bomberList.begin(), bomberList.end(), [](const Bomber& b) { return !b.alive; }), bomberList.end());
    for (Spark& s : sparkList) {
        s.x += s.vx * dt;
        s.y += s.vy * dt;
        s.vy += 40.0f * dt;
        s.life -= dt;
    }
    sparkList.erase(std::remove_if(sparkList.begin(), sparkList.end(), [](const Spark& s) { return s.life <= 0.0f; }), sparkList.end());
    for (Popup& p : popupList) {
        p.y -= 8.0f * dt;
        p.life -= dt;
    }
    popupList.erase(std::remove_if(popupList.begin(), popupList.end(), [](const Popup& p) { return p.life <= 0.0f; }), popupList.end());

    if (state == Phase::playing) {
        // the last city gone: a moment for it, then the end
        if (citiesLeft() == 0) {
            if (overIn < 0.0f) overIn = 2.0f;
            if ((overIn -= dt) <= 0.0f) {
                state = Phase::over;
                overIn = -1.0f;
                hiScore = std::max(hiScore, points);
                cue(Sound::over, 0.5f * w, 50.0f);
            }
            return;
        }
        const bool friendlyFire = std::any_of(blastList.begin(), blastList.end(), [](const Blast& b) { return !b.hostile; });
        if (toLaunch == 0 && warheadList.empty() && bomberList.empty() && shotList.empty() && !friendlyFire) {
            state = Phase::bonus;
            countedAmmo = countedCities = 0;
            bonusIn = 0.8f;
        }
    } else if (state == Phase::bonus && (bonusIn -= dt) <= 0.0f) {
        // the rounds left, one by one, then the cities
        Battery* left = nullptr;
        for (Battery& b : batteryList)
            if (b.alive && b.ammo > 0) { left = &b; break; }
        if (counted) {
            beginWave();
        } else if (left) {
            --left->ammo;
            ++countedAmmo;
            award(5, left->x, ground - 10.0f, 0);
            popupList.pop_back();   // no number over every round
            cue(Sound::bonus, left->x, 50.0f);
            bonusIn = 0.06f;
        } else if (countedCities < citiesLeft()) {
            int n = 0;
            for (const City& c : cityList)
                if (c.alive && n++ == countedCities) {
                    award(100, c.x, ground - 12.0f, 0);
                    cue(Sound::bonus, c.x, 20.0f, 1.2f);
                }
            ++countedCities;
            bonusIn = 0.3f;
        } else {
            counted = true;
            bonusIn = 1.4f;
        }
    }
}

}  // namespace arcade
