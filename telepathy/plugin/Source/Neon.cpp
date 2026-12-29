#include "Neon.hpp"

#include <array>
#include <cmath>
#include <vector>

namespace neon {

const juce::Colour night{0xff070714};
const juce::Colour white{0xfff4f0ff};
const juce::Colour dim{0xff8a86b8};
const juce::Colour pink{0xffff2bd6};
const juce::Colour cyan{0xff21e6ff};

namespace {

/// The cell's palette, in its order.
constexpr std::array<std::uint32_t, 14> palette = {0xffff2e55, 0xffff8a1f, 0xffffe234, 0xff3dff6e, 0xff21f3ff,
                                                   0xff3d7dff, 0xff8a5bff, 0xffcf3bff, 0xffff2bb0, 0xffffa58f,
                                                   0xff1fd6a8, 0xffb6ff3d, 0xff9fc4ff, 0xfff4f0ff};
constexpr std::uint32_t offColour = 0xff4a4770;

constexpr int glyphWide = 5, glyphHigh = 5, glyphGap = 1;

/// @brief The five rows of @p c, each a bitmask of five pixels; nothing for a letter there is none of.
const std::uint8_t* glyph(juce::juce_wchar c)
{
    // the font of brain/src/MIXER/GLITCH/panel.lua, a row to a byte
    static const std::array<std::uint8_t, 5> letters[] = {
        {0x0E, 0x11, 0x1F, 0x11, 0x11}, {0x1E, 0x11, 0x1E, 0x11, 0x1E}, {0x0F, 0x10, 0x10, 0x10, 0x0F},
        {0x1E, 0x11, 0x11, 0x11, 0x1E}, {0x1F, 0x10, 0x1E, 0x10, 0x1F}, {0x1F, 0x10, 0x1E, 0x10, 0x10},
        {0x0F, 0x10, 0x13, 0x11, 0x0F}, {0x11, 0x11, 0x1F, 0x11, 0x11}, {0x0E, 0x04, 0x04, 0x04, 0x0E},
        {0x07, 0x02, 0x02, 0x12, 0x0C}, {0x11, 0x12, 0x1C, 0x12, 0x11}, {0x10, 0x10, 0x10, 0x10, 0x1F},
        {0x11, 0x1B, 0x15, 0x11, 0x11}, {0x11, 0x19, 0x15, 0x13, 0x11}, {0x0E, 0x11, 0x11, 0x11, 0x0E},
        {0x1E, 0x11, 0x1E, 0x10, 0x10}, {0x0E, 0x11, 0x15, 0x12, 0x0D}, {0x1E, 0x11, 0x1E, 0x12, 0x11},
        {0x0F, 0x10, 0x0E, 0x01, 0x1E}, {0x1F, 0x04, 0x04, 0x04, 0x04}, {0x11, 0x11, 0x11, 0x11, 0x0E},
        {0x11, 0x11, 0x11, 0x0A, 0x04}, {0x11, 0x11, 0x15, 0x1B, 0x11}, {0x11, 0x0A, 0x04, 0x0A, 0x11},
        {0x11, 0x0A, 0x04, 0x04, 0x04}, {0x1F, 0x02, 0x04, 0x08, 0x1F}};
    static const std::array<std::uint8_t, 5> digits[] = {
        {0x0E, 0x13, 0x15, 0x19, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x0E}, {0x1E, 0x01, 0x0E, 0x10, 0x1F},
        {0x1E, 0x01, 0x0E, 0x01, 0x1E}, {0x11, 0x11, 0x1F, 0x01, 0x01}, {0x1F, 0x10, 0x1E, 0x01, 0x1E},
        {0x0E, 0x10, 0x1E, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08}, {0x0E, 0x11, 0x0E, 0x11, 0x0E},
        {0x0E, 0x11, 0x0F, 0x01, 0x0E}};
    static const std::array<std::uint8_t, 5> dash = {0x00, 0x00, 0x0E, 0x00, 0x00};
    static const std::array<std::uint8_t, 5> plus = {0x00, 0x04, 0x0E, 0x04, 0x00};
    static const std::array<std::uint8_t, 5> slash = {0x01, 0x02, 0x04, 0x08, 0x10};
    static const std::array<std::uint8_t, 5> stop = {0x00, 0x00, 0x00, 0x00, 0x04};
    static const std::array<std::uint8_t, 5> percent = {0x19, 0x02, 0x04, 0x10, 0x13};
    static const std::array<std::uint8_t, 5> less = {0x02, 0x04, 0x08, 0x04, 0x02};
    static const std::array<std::uint8_t, 5> more = {0x08, 0x04, 0x02, 0x04, 0x08};
    static const std::array<std::uint8_t, 5> colon = {0x00, 0x04, 0x00, 0x04, 0x00};
    static const std::array<std::uint8_t, 5> open = {0x02, 0x04, 0x04, 0x04, 0x02};
    static const std::array<std::uint8_t, 5> close = {0x08, 0x04, 0x04, 0x04, 0x08};
    static const std::array<std::uint8_t, 5> star = {0x00, 0x15, 0x0E, 0x15, 0x00};
    static const std::array<std::uint8_t, 5> comma = {0x00, 0x00, 0x00, 0x04, 0x08};

    if (c >= 'a' && c <= 'z') c = static_cast<juce::juce_wchar>(c - 'a' + 'A');
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'].data();
    if (c >= '0' && c <= '9') return digits[c - '0'].data();
    switch (c) {
    case '-': return dash.data();
    case '+': return plus.data();
    case '/': return slash.data();
    case '.': return stop.data();
    case '%': return percent.data();
    case '<': return less.data();
    case '>': return more.data();
    case ':': return colon.data();
    case '(': return open.data();
    case ')': return close.data();
    case '*': return star.data();
    case ',': return comma.data();
    default: return nullptr;
    }
}

}  // namespace

juce::Colour of(int i)
{
    if (i < 0) return juce::Colour(offColour);
    return juce::Colour(palette[static_cast<std::size_t>(i) % palette.size()]);
}

int widthOf(const juce::String& text, int dot)
{
    const int letters = text.length();
    if (letters <= 0) return 0;
    return (letters * (glyphWide + glyphGap) - glyphGap) * dot;
}

int fit(const juce::String& text, int width, int dot)
{
    const int letters = text.length();
    if (letters <= 0) return dot;
    const int each = letters * (glyphWide + glyphGap) - glyphGap;
    return juce::jlimit(1, dot, width / juce::jmax(1, each));
}

int write(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, int dot, juce::Colour colour,
          Align align, float glow)
{
    const int size = fit(text, area.getWidth(), dot);
    const int wide = widthOf(text, size);
    const int spare = area.getWidth() - wide;
    const int x = area.getX() + (align == Align::left ? 0 : align == Align::centre ? spare / 2 : spare);
    const int y = area.getY();

    // the light around it: the same pixels, bigger and faint. Only on big letters: on small ones it
    // fills the gaps between their pixels, which is all that makes them letters
    glow = size >= glowFrom ? juce::jmin(glow, static_cast<float>(size) * 0.4f) : 0.0f;
    if (glow > 0.0f) {
        g.setColour(colour.withAlpha(0.25f));
        for (int i = 0; i < text.length(); ++i) {
            const std::uint8_t* rows = glyph(text[i]);
            if (!rows) continue;
            const int cx = x + i * (glyphWide + glyphGap) * size;
            for (int r = 0; r < glyphHigh; ++r)
                for (int b = 0; b < glyphWide; ++b)
                    if (rows[r] >> (glyphWide - 1 - b) & 1)
                        g.fillRect(static_cast<float>(cx + b * size) - glow, static_cast<float>(y + r * size) - glow,
                                   static_cast<float>(size) + glow * 2.0f, static_cast<float>(size) + glow * 2.0f);
        }
    }

    g.setColour(colour);
    for (int i = 0; i < text.length(); ++i) {
        const std::uint8_t* rows = glyph(text[i]);
        if (!rows) continue;
        const int cx = x + i * (glyphWide + glyphGap) * size;
        for (int r = 0; r < glyphHigh; ++r)
            for (int b = 0; b < glyphWide; ++b)
                if (rows[r] >> (glyphWide - 1 - b) & 1) g.fillRect(cx + b * size, y + r * size, size, size);
    }
    return size;
}

std::vector<juce::String> wrap(const juce::String& text, int width, int dot)
{
    std::vector<juce::String> lines;
    juce::String line;
    for (const juce::String& word : juce::StringArray::fromTokens(text, " ", "")) {
        if (word.isEmpty()) {   // the runs of spaces that part one thing from the next stay in a line
            if (line.isNotEmpty()) line += " ";
            continue;
        }
        const juce::String longer = line.isEmpty() ? word : line + " " + word;
        if (line.isNotEmpty() && widthOf(longer.trimEnd(), dot) > width) {
            lines.push_back(line.trimEnd());
            line = word;
        } else {
            line = longer;
        }
    }
    if (line.trim().isNotEmpty()) lines.push_back(line.trimEnd());
    return lines;
}

int lineHeight(int dot) { return (glyphHigh + 2) * dot; }

int heightOf(const juce::String& text, int width, int dot)
{
    return static_cast<int>(wrap(text, width, dot).size()) * lineHeight(dot);
}

int writeLines(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, int dot, juce::Colour colour,
               Align align, float glow)
{
    int y = area.getY();
    for (const juce::String& line : wrap(text, area.getWidth(), dot)) {
        write(g, line, area.withY(y).withHeight(lineHeight(dot)), dot, colour, align, glow);
        y += lineHeight(dot);
    }
    return y - area.getY();
}

void glassBox(juce::Graphics& g, juce::Rectangle<float> box, juce::Colour edge, bool lit, float line)
{
    g.setColour(juce::Colour(0xff0c0a22).withAlpha(0.72f));
    g.fillRect(box);
    if (lit) {
        g.setColour(edge.withAlpha(0.30f));
        g.fillRect(box);
    }
    g.setColour(edge.withAlpha(lit ? 1.0f : 0.55f));
    g.drawRect(box, line);
}

void sky(juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour(night);
    g.fillRect(area);
    const auto w = static_cast<float>(area.getWidth());
    const auto h = static_cast<float>(area.getHeight());
    const float horizon = area.getY() + h * 0.42f;
    const float line = juce::jmax(1.0f, h / 300.0f);

    for (int i = 0; i < 14; ++i) {   // the lines lying down, closer together towards the horizon
        const float t = static_cast<float>(i) / 13.0f;
        const float y = horizon + (h - horizon + area.getY()) * t * t;
        g.setColour(pink.withAlpha(0.10f + 0.012f * static_cast<float>(i)));
        g.fillRect(static_cast<float>(area.getX()), y, w, line);
    }
    g.setColour(pink.withAlpha(0.13f));
    for (int i = -12; i <= 12; ++i) {   // and the ones running away from it
        const float from = area.getX() + w * 0.5f + static_cast<float>(i) * w * 0.035f;
        const float to = area.getX() + w * 0.5f + static_cast<float>(i) * w * 0.16f;
        g.drawLine(from, horizon, to, static_cast<float>(area.getBottom()), line);
    }
}

void meter(juce::Graphics& g, juce::Rectangle<float> area, int count, int lit, juce::Colour colour)
{
    if (count <= 0) return;
    const float each = area.getWidth() / static_cast<float>(count);
    const float gap = juce::jmax(1.0f, each * 0.12f);
    for (int i = 0; i < count; ++i) {
        const juce::Rectangle<float> block(area.getX() + static_cast<float>(i) * each, area.getY(),
                                           juce::jmax(1.0f, each - gap), area.getHeight());
        g.setColour(colour.withAlpha(i < lit ? 0.95f : 0.13f));
        g.fillRect(block);
    }
}

void wave(juce::Graphics& g, juce::Rectangle<float> area, const float* peaks, int count, juce::Colour colour,
          float played)
{
    if (!peaks || count <= 0 || area.getHeight() <= 0.0f) return;

    const float middle = area.getCentreY();
    const float reach = area.getHeight() * 0.5f;
    const float each = area.getWidth() / static_cast<float>(count);
    const float wide = juce::jmax(1.0f, each - juce::jmax(1.0f, each * 0.2f));
    const float through = played * static_cast<float>(count);

    // the centre line, so an empty or silent stretch still reads as a loop rather than as nothing
    g.setColour(colour.withAlpha(0.22f));
    g.fillRect(juce::Rectangle<float>(area.getX(), middle - 0.5f, area.getWidth(), 1.0f));

    for (int i = 0; i < count; ++i) {
        const float peak = juce::jlimit(0.0f, 1.0f, peaks[static_cast<std::size_t>(i)]);
        const float high = juce::jmax(1.0f, peak * reach);
        const bool behind = played >= 0.0f && static_cast<float>(i) <= through;
        g.setColour(colour.withAlpha(behind ? 0.95f : 0.45f));
        g.fillRect(juce::Rectangle<float>(area.getX() + static_cast<float>(i) * each, middle - high, wide, high * 2.0f));
    }
}

}  // namespace neon
