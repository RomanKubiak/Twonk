#include "Effects.hpp"

#include <algorithm>
#include <atomic>
#include <array>
#include <cstdio>

/// @file Effects.cpp
/// @brief The effect types, the strip's values and the slot.

namespace fx {

namespace {

std::atomic<SidechainReader> sidechainReader{nullptr};
std::atomic<void*> sidechainContext{nullptr};
std::atomic<ExternalHook> externalHook{nullptr};
std::atomic<void*> externalContext{nullptr};
std::atomic<HardwareHook> hardwareHook{nullptr};
std::atomic<void*> hardwareContext{nullptr};
// the transport for the block running now (the audio thread writes and reads it)
Timing blockTiming;

const std::array<TypeInfo, typeCount>& types()
{
    static const std::array<TypeInfo, typeCount> list = [] {
        std::array<TypeInfo, typeCount> t{};
        // every insert is a cell (CellRack), whose values are its own; the strip's EQ and COMP
        // run here, with these
        t[none].name = "NONE";
        t[ladder].name = "FILTER";
        t[eq].name = "EQ";
        t[eq].paramCount = eqValueCount;
        t[eq].params = {{{"LOW", eqDefaults[eqLow]}, {"MID", eqDefaults[eqMid]}, {"MID FREQ", eqDefaults[eqMidFreq]},
                         {"HIGH", eqDefaults[eqHigh]}, {"LOW CUT", eqDefaults[eqLowCut]}, {"HIGH CUT", eqDefaults[eqHighCut]}}};
        t[comp].name = "COMP";
        t[comp].paramCount = compValueCount;
        t[comp].params = {{{"THRESH", compDefaults[compThreshold]}, {"RATIO", compDefaults[compRatio]},
                           {"ATTACK", compDefaults[compAttack]}, {"RELEASE", compDefaults[compRelease]},
                           {"MAKEUP", compDefaults[compMakeup]}, {"MIX", compDefaults[compMix]}}};
        t[drive].name = "DRIVE";
        t[reverb].name = "REVERB";
        t[stardust].name = "STARDUST";
        t[vacmod].name = "VACMOD";
        t[bbd].name = "BBD";
        t[tube2k2m].name = "2K2M";
        t[spring].name = "SPRING";
        t[alienator].name = "ALIENATOR";
        t[drop].name = "DROP";
        t[grains].name = "GRAINS";
        t[tresonator].name = "T-RESONATOR";
        t[glitch].name = "GLITCH";
        t[openrig].name = "OPENRIG";
        t[sher].name = "SHER";
        t[external].name = "EXTERNAL";
        t[tuner].name = "TUNER";
        t[resonator].name = "RESONATOR";
        t[comb].name = "COMB";
        t[ps101].name = "PS-101";
        t[metasonix].name = "METASONIX";
        t[comp3630].name = "3630";
        t[bbe362].name = "BBE 362";
        t[quadraverb].name = "QUADRAVERB";
        t[jd990].name = "JD-990";
        t[lex224].name = "LEX 224";
        t[delay].name = "DELAY";
        t[riot].name = "RIOT";
        t[endless].name = "ENDLESS";
        t[choruz].name = "CHORUZ";
        t[fcomp].name = "FCOMP";
        t[pulteq].name = "PULTEQ";
        t[openfilter].name = "OPENFILTER";
        t[tube2k2drive].name = "2K2DRIVE";
        t[dingdong].name = "DING DONG";
        return t;
    }();
    return list;
}

}  // namespace

void setTransport(const Timing& timing) { blockTiming = timing; }

bool isCell(int type) { return type > none && type < typeCount && type != external; }

void setExternal(ExternalHook hook, void* context)
{
    externalContext.store(context, std::memory_order_release);
    externalHook.store(hook, std::memory_order_release);
}

void setHardware(HardwareHook hook, void* context)
{
    hardwareContext.store(context, std::memory_order_release);
    hardwareHook.store(hook, std::memory_order_release);
}

void setSidechain(SidechainReader reader, void* context)
{
    sidechainContext.store(context, std::memory_order_release);
    sidechainReader.store(reader, std::memory_order_release);
}

const float* sidechainOf(int track)
{
    const SidechainReader read = sidechainReader.load(std::memory_order_acquire);
    return read ? read(sidechainContext.load(std::memory_order_acquire), track) : nullptr;
}

const TypeInfo& typeInfo(int type)
{
    return types()[static_cast<std::size_t>(std::clamp(type, 0, typeCount - 1))];
}

void valueText(int type, int param, float value, char* out, std::size_t size)
{
    if (type == eq) eqText(param, value, out, size);
    else if (type == comp) compText(param, value, out, size);
    else std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0);
}

// ---- Slot -----------------------------------------------------------------------------------

Slot::Slot()
{
    for (std::atomic<float>& p : params)
        p.store(0.0f, std::memory_order_relaxed);
}

void Slot::setSampleRate(float rate)
{
    equalizer.setSampleRate(rate);
    compressor.setSampleRate(rate);
}

void Slot::setType(int newType) { type.store(std::clamp(newType, 0, typeCount - 1), std::memory_order_release); }

void Slot::setParam(int param, float value)
{
    if (param >= 0 && param < paramsPerSlot)
        params[static_cast<std::size_t>(param)].store(std::clamp(value, 0.0f, 1.0f), std::memory_order_relaxed);
}

void Slot::process(float* left, float* right, unsigned int frames)
{
    const int wanted = type.load(std::memory_order_relaxed);
    const bool started = wanted != active;
    active = wanted;
    // the mean of what the core's modulation adds to value i this block
    const auto meanMod = [&](std::size_t i) {
        float sum = 0.0f;
        for (unsigned int f = 0; f < frames; ++f) sum += modSource[i][f];
        return modDepth[i] * sum / static_cast<float>(frames);
    };
    if (strip) {
        if (active == eq || active == comp) {
            std::array<float, paramsPerSlot> values;
            for (std::size_t i = 0; i < values.size(); ++i) {
                const float v = params[i].load(std::memory_order_relaxed);
                values[i] = modSource[i] && frames > 0 ? std::clamp(v + meanMod(i), 0.0f, 1.0f) : v;
            }
            if (active == eq) {
                if (started) equalizer.reset();
                equalizer.configure(values.data());
                equalizer.process(left, right, frames);
            } else {
                if (started) compressor.reset();
                gainReduction.store(compressor.process(left, right, frames, values.data()), std::memory_order_relaxed);
            }
        }
        modSource.fill(nullptr);   // for this block only: the engine sets them again for the next
        return;
    }
    if (!isCell(active)) {
        modSource.fill(nullptr);
        const HardwareHook hardware = active == external ? hardwareHook.load(std::memory_order_acquire) : nullptr;
        if (hardware) hardware(hardwareContext.load(std::memory_order_acquire), index, left, right, frames);
        return;
    }
    std::uint64_t cellMask = 0;   // the cell's values moved: their means go to it with the block
    if (frames > 0)
        for (std::size_t i = 0; i < cellMod.size(); ++i) {
            if (!modSource[i]) continue;
            cellMod[i] = meanMod(i);
            cellMask |= std::uint64_t{1} << i;
        }
    modSource.fill(nullptr);
    // through the cell (a block late, or waited for); with no cell yet the signal passes untouched
    const ExternalHook hook = externalHook.load(std::memory_order_acquire);
    if (hook)
        hook(externalContext.load(std::memory_order_acquire), index, left, right, frames, blockTiming, cellMod.data(), cellMask);
}

}  // namespace fx
