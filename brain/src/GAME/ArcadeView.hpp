#pragma once

#include "ArcadeGame.hpp"
#include "ArcadeSynth.hpp"

#include "imgui.h"

#include <chrono>

class Parameters;

/// @file ArcadeView.hpp
/// @brief NEON SIEGE on the screen.

/// @brief The strip's GAME page: NEON SIEGE in the glitch look, played by touch.
///
/// Every finger that lands on the sky fires (several at once, from the batteries nearest
/// each). Its sounds go to the game's synth (Engine::sfx), on the mixer's GAME strip, so
/// the LOOP page records them with the rest; their controls are parameters ("sfx.*"), edited
/// on the CHIP page. The title chooses the mods.
class ArcadeView {
public:
    /// @brief Over the game's synth and the parameters its sounds are (neither owned).
    ArcadeView(arcade::Synth& synth, Parameters& params) : synth(synth), params(params) {}
    /// @brief Move the world on by the time since the last frame, draw it, take the touches, play its sounds.
    ///        After a quarter of a second not shown it goes on from where it was.
    void draw(ImVec2 pos, ImVec2 size);
    /// @brief Play sound @p s as the session has it (the CHIP page's TEST too). Control thread.
    /// @p pan -1..1, @p pitch a ratio, @p gain over its LEVEL.
    static void play(arcade::Synth& synth, Parameters& params, arcade::Sound s, float pan = 0.0f, float pitch = 1.0f, float gain = 1.0f);
    arcade::Game& game() { return world; }   ///< the one it plays

private:
    void drawWorld(ImDrawList* d, ImVec2 o, float k, ImVec2 size);
    void drawTitle(ImDrawList* d, ImVec2 pos, ImVec2 size);
    void drawHud(ImDrawList* d, ImVec2 pos, ImVec2 size);

    arcade::Synth& synth;
    Parameters& params;
    arcade::Game world{0x5eed1234u};
    unsigned mods = 0;
    std::chrono::steady_clock::time_point last{};
    bool paused = false;
};
