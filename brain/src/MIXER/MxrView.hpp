#pragma once

#include "UI/View.hpp"

#include <array>
#include <cstdint>

class MxrControl;

/// @file MxrView.hpp
/// @brief The MXR screen: the twonk mixer's own controls.

/// @brief The twonk mixer (the Teensy with the 8x8 audio boards) on screen, as MxrControl
///        has it: its analogue inputs and the core's channels as console strips, with the chosen
///        strip's EQ, compressor and sends beside them; what each of its outputs plays; and its
///        delay, reverb and master.
///
/// It is not the core's mixer (the MIX screen): these strips run in the mixer itself, so what
/// is plugged into it is mixed with no delay, whatever the core does.
class MxrView : public View {
public:
    explicit MxrView(MxrControl& control) : mxr(control) {}   ///< @param control not owned.

    const char* name() const override { return "MXR"; }
    TabColours tabColours() const override { return {{IM_COL32(96, 150, 92, 255), IM_COL32(150, 190, 140, 255)}, 2}; }
    void draw(ImVec2 pos, ImVec2 size) override;

    int currentPage() const { return page; }   ///< @brief 0 the inputs, 1 the core's channels, 2 the outputs, 3 the effects.
    void setPage(int p) { page = p < 0 || p >= pageCount ? 0 : p; }   ///< @brief Show that page; any other number shows the first.

private:
    enum Page { inputs, core, outputs, effects, pageCount };
    void drawStrips(ImVec2 pos, ImVec2 size, int first);
    void drawStrip(int strip, ImVec2 pos, ImVec2 size);
    void drawMain(ImVec2 pos, ImVec2 size);
    void drawDetail(int strip, ImVec2 pos, ImVec2 size);
    void drawOutputs(ImVec2 pos, ImVec2 size);
    void drawEffects(ImVec2 pos, ImVec2 size);

    /// @brief A knob for parameter @p index of @p target, its name and value on it.
    void knob(std::uint8_t target, std::uint8_t index, ImVec2 pos, ImVec2 size, int style, const char* label = nullptr);
    /// @brief A lit key for an on/off parameter.
    void key(std::uint8_t target, std::uint8_t index, ImVec2 pos, ImVec2 size, const char* label, ImU32 text = 0);
    /// @brief A fader for a level in dB, with @p meters (dB each) as LED columns beside it.
    void fader(std::uint8_t target, std::uint8_t index, ImVec2 pos, ImVec2 end, const float* meters, int count, float* shown, float reduction = 0.0f);

    MxrControl& mxr;
    int page = inputs;
    std::array<int, 2> chosen{0, 16};         ///< the strip in the detail panel, of each strip page
    std::array<float, 32> inShown{};          ///< each meter as drawn, falling (0 - 1 of the scale)
    std::array<float, 32> outShown{};
    std::array<float, 2> mainShown{};
};
