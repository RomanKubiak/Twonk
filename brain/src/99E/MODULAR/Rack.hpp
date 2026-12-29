#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "runtime/Cell.hpp"

/// @file Rack.hpp
/// @brief The modular rack's frame: the modules there can be, their values and jacks, and the cables.
///
/// A module is there while its `at` is not 0: its place in the row. A cable is a value of the input it goes into:
/// `<module>.<jack>.from`, the number of the output it comes from (@c rack::outCode), 0 for none. So an input takes one
/// cable, and an output as many as one likes (stacking plugs). The numbers, the ids and the order of @c list are
/// kept in sessions: add at the end.
namespace rack {

enum Kind : int { collide4, midiCv, mult, audioIo, cvMidi, bxr, vco, vcf, adsr, lfo, vca, mixer, filters, scope, decay, bbd, spinFv1, baby, envelator, borg, mixolator, woggle, own, sequantizer, jag, classic, city, omni, kinds };
constexpr int faustCount = 13;   ///< The programs there are in Faust (Faust.hpp).

constexpr int outsEach = 16;   ///< The room for outputs a module has in the cables' numbers.

struct Place {
    Kind kind;
    const char* id;
    const char* name;
};
inline constexpr Place list[] = {
    {collide4, "co1", "COLLIDE 4 1"}, {collide4, "co2", "COLLIDE 4 2"}, {midiCv, "mc1", "MIDI-CV 1"}, {midiCv, "mc2", "MIDI-CV 2"},
    {mult, "mu1", "MULT 1"},          {mult, "mu2", "MULT 2"},          {mult, "mu3", "MULT 3"},      {mult, "mu4", "MULT 4"},
    {audioIo, "io1", "AUDIO I/O"},    {cvMidi, "cm1", "CV-MIDI"},        {bxr, "bx1", "BXR 1"},            {bxr, "bx2", "BXR 2"},
    // the Faust modules; the first of each before the rest, as the core can modulate the first 64 knobs only
    {vcf, "vf1", "VCF 1"},            {vco, "vo1", "VCO 1"},            {lfo, "lf1", "LFO 1"},        {vca, "va1", "VCA 1"},
    {adsr, "ad1", "ADSR 1"},          {mixer, "mx1", "MIXER 1"},        {vco, "vo2", "VCO 2"},        {vco, "vo3", "VCO 3"},
    {vcf, "vf2", "VCF 2"},            {adsr, "ad2", "ADSR 2"},          {adsr, "ad3", "ADSR 3"},      {lfo, "lf2", "LFO 2"},
    {vca, "va2", "VCA 2"},            {vca, "va3", "VCA 3"},            {mixer, "mx2", "MIXER 2"},
    {filters, "fl1", "FILTERS 1"},    {filters, "fl2", "FILTERS 2"},    {scope, "sc1", "SCOPE 1"},    {scope, "sc2", "SCOPE 2"},
    {decay, "dc1", "DECAY 1"},        {decay, "dc2", "DECAY 2"},        {bbd, "bd1", "BBD 1"},            {bbd, "bd2", "BBD 2"},
    {spinFv1, "fv1", "FV-1 1"},       {spinFv1, "fv2", "FV-1 2"},
    {baby, "ba1", "BABY 10"},
    // after the Wiard 300 series
    {envelator, "en1", "ENVELATOR 1"}, {borg, "bo1", "BORG FILTERS 1"}, {mixolator, "mi1", "MIXOLATOR 1"}, {woggle, "wo1", "WOGGLE BUG 1"},
    {envelator, "en2", "ENVELATOR 2"}, {borg, "bo2", "BORG FILTERS 2"}, {mixolator, "mi2", "MIXOLATOR 2"}, {woggle, "wo2", "WOGGLE BUG 2"},
    // folders of the user's (Own.hpp)
    {own, "ow1", "MODULE 1"}, {own, "ow2", "MODULE 2"}, {own, "ow3", "MODULE 3"}, {own, "ow4", "MODULE 4"},
    {own, "ow5", "MODULE 5"}, {own, "ow6", "MODULE 6"}, {own, "ow7", "MODULE 7"}, {own, "ow8", "MODULE 8"},
    // the rest of the Wiard 300 series
    {sequantizer, "sq1", "SEQUANTIZER 1"}, {jag, "jg1", "JAG 1"}, {classic, "cl1", "CLASSIC VCO 1"}, {city, "wc1", "WAVEFORM CITY 1"}, {omni, "om1", "OMNI FILTER 1"},
    {sequantizer, "sq2", "SEQUANTIZER 2"}, {jag, "jg2", "JAG 2"}, {classic, "cl2", "CLASSIC VCO 2"}, {city, "wc2", "WAVEFORM CITY 2"}, {omni, "om2", "OMNI FILTER 2"},
};
constexpr int modules = static_cast<int>(std::size(list));
constexpr int codes = 1 + modules * outsEach;   ///< Output numbers, 0 for no cable.
constexpr int outCode(int module, int out) { return 1 + module * outsEach + out; }

/// @brief A knob, a fader or a switch. With names it is a choice.
struct Value {
    const char* id;
    const char* label;
    float min, max, def;
    std::array<const char*, 8> names{};
    /// @brief How it is written: "%.0f" and the like, null for the module's own words.
    const char* format = nullptr;
    int count() const
    {
        int n = 0;
        while (n < 8 && names[static_cast<std::size_t>(n)]) ++n;
        return n;
    }
};
struct Jack {
    const char* id;
    const char* label;
};

/// @brief A kind of module: what is on its panel.
struct Panel {
    const char* id;
    std::vector<Value> knobs;      ///< Those the MOD page can move: they come first in the cell.
    std::vector<Value> settings;
    std::vector<Jack> ins, outs;
    std::vector<const char*> lamps{};   ///< At most four, Module::lamp: what no output shows.
};
const Panel& panelOf(Kind kind);

/// @brief One module, running. Its jacks are arrays of volts: the rack fills @c in before each sample.
class Module {
public:
    virtual ~Module() = default;
    virtual void prepare(double rate) = 0;
    virtual void clear() = 0;
    /// @brief The knobs and settings have moved.
    virtual void set(const float* knobs, const float* settings) = 0;
    /// @brief Before a block's first sample: its MIDI (all of it), its transport.
    virtual void begin(const cell::Io&) {}
    /// @brief A message on frame @p frame of the block, just before that sample.
    virtual void midi(const cell::MidiEvent&) {}
    virtual void sample(int frame) = 0;
    virtual void end(const cell::Io&) {}
    /// @brief The words for one of its values, where @ref Value::format has none. False: as the core would.
    virtual bool text(bool /*knob*/, int /*index*/, float /*value*/, char* /*to*/, std::size_t /*size*/) const { return false; }

    std::array<double, 16> in{};
    std::array<double, outsEach> out{};
    std::array<double, 4> lamp{};
    std::uint32_t plugged = 0;   ///< Bit i: input i has a cable; without one it has what the module gives it itself.
    std::uint32_t wanted = 0;    ///< Bit i: output i goes somewhere.
    bool has(int input) const { return (plugged >> input & 1u) != 0; }
};

/// @brief Where a module's values are in the cell's.
struct Layout {
    struct Of {
        int knobs, at, settings, jacks, meters, lamps;
    };
    std::array<Of, modules> of{};
    int note = 0, velocity = 0, faust = 0, page = 0, count = 0;   ///< (faust: a value for each Faust program; page: which of the FV-1's programs the eight after it name)
    int level = 0, over = 0, outLevels = 0, flashes = 0, hertz = 0, counts = 0, meters = 0;   ///< COLLIDE 4's lamps, two each; the AUDIO I/O's outputs; the BXRs' geiger lamps, two each; the SCOPEs' frequencies, two each; the DECAYs' clicks, all and a second; the end.
    Layout()
    {
        for (int m = 0; m < modules; ++m) {
            of[static_cast<std::size_t>(m)].knobs = count;
            count += static_cast<int>(panelOf(list[m].kind).knobs.size());
        }
        for (int m = 0; m < modules; ++m) {
            const Panel& p = panelOf(list[m].kind);
            Of& o = of[static_cast<std::size_t>(m)];
            o.at = count++;
            o.settings = count, count += static_cast<int>(p.settings.size());
            o.jacks = count, count += static_cast<int>(p.ins.size());
            o.meters = meters, meters += static_cast<int>(p.outs.size());
        }
        note = count++, velocity = count++, faust = count, count += faustCount, page = count, count += 9;
        level = meters, meters += 2;
        over = meters, meters += 2;
        outLevels = meters, meters += 4;
        flashes = meters, meters += 4;
        hertz = meters, meters += 4;
        counts = meters, meters += 4;
        for (int m = 0; m < modules; ++m) of[static_cast<std::size_t>(m)].lamps = meters, meters += static_cast<int>(panelOf(list[m].kind).lamps.size());
    }
};
const Layout& layout();
void describe(cell::Descriptor& d);
/// @brief "COLLIDE 4 1 MON": the output with number @p code.
std::string outName(int code);

}  // namespace rack
