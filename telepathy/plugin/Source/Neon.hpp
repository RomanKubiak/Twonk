#pragma once

#include <juce_graphics/juce_graphics.h>

#include <vector>

/// @file Neon.hpp
/// @brief The GLITCH cell's look, in a plugin: neon on a night sky, everything in square pixels.
///
/// The colours and the five-by-five letters are the ones in `brain/src/MIXER/GLITCH/panel.lua`, so the
/// plugin and the cell are plainly the same instrument. Nothing here uses a system font: text is
/// drawn as pixels, which is what makes it look the way it does at any size.
namespace neon {

/// @brief Where everything sits: the night sky behind the panel.
extern const juce::Colour night;
extern const juce::Colour white;
extern const juce::Colour dim;
extern const juce::Colour pink;
extern const juce::Colour cyan;

/// @brief One of the fourteen neon colours; @p i wraps, and -1 is the dim one things are off in.
juce::Colour of(int i);

/// @brief How wide @p text is, in pixels of size @p dot.
int widthOf(const juce::String& text, int dot);

/// @brief The biggest pixel size at which @p text fits in @p width, never more than @p dot.
int fit(const juce::String& text, int width, int dot);

/// @brief The smallest pixel size that still reads as letters on a screen: below it text wraps
///        rather than shrinks (see @ref writeLines).
constexpr int smallest = 2;

/// @brief The pixel size from which text has a glow; smaller letters are drawn plain.
constexpr int glowFrom = 4;

/// @brief @p text broken into lines no wider than @p width at pixel size @p dot, at its spaces.
std::vector<juce::String> wrap(const juce::String& text, int width, int dot);

/// @brief The height of one line of text at pixel size @p dot, the gap under it included.
int lineHeight(int dot);

/// @brief How tall @p text is once wrapped into @p width at pixel size @p dot.
int heightOf(const juce::String& text, int width, int dot);

/// @brief How text is placed across the space it is given.
enum class Align { left, centre, right };

/// @brief Draws @p text as square pixels.
/// @param area where it goes; it is placed across the width and at the top of it.
/// @param dot how big one pixel of a letter is.
/// @param glow how far the light around it reaches, in pixels (0: none).
/// @return the pixel size it was actually drawn at, which may be less than @p dot to make it fit.
int write(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, int dot, juce::Colour colour,
          Align align = Align::left, float glow = 0.0f);

/// @brief Draws @p text at pixel size @p dot, wrapped into lines that fit @p area's width.
/// @return the height it took.
int writeLines(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, int dot, juce::Colour colour,
               Align align = Align::left, float glow = 0.0f);

/// @brief A box of dark glass with a neon edge, as every panel of the cell is.
/// @param lit whether it is the one in use, which fills it with its own colour.
void glassBox(juce::Graphics& g, juce::Rectangle<float> box, juce::Colour edge, bool lit, float line = 1.0f);

/// @brief The night sky: the horizon's lines and the ones running away from it.
void sky(juce::Graphics& g, juce::Rectangle<int> area);

/// @brief A row of lit and unlit blocks, as the cell shows a pattern.
/// @param lit how many of @p count are lit.
void meter(juce::Graphics& g, juce::Rectangle<float> area, int count, int lit, juce::Colour colour);

/// @brief A loop's shape, as a row of bars standing out from the middle line.
/// @param peaks @p count values from 0 to 1; drawn above and below the centre, as a waveform reads.
/// @param played how far through the loop it is, 0 to 1; the part already gone is drawn brighter.
///        Pass a negative value for a loop that is not playing, which draws it all the same.
void wave(juce::Graphics& g, juce::Rectangle<float> area, const float* peaks, int count, juce::Colour colour,
          float played = -1.0f);

}  // namespace neon
