#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace Steinberg
{
class IBStream;
}

namespace nb
{
using VstParamId = std::uint32_t;
constexpr VstParamId kBiteParam = 0;
constexpr VstParamId kDecayParam = 1;
constexpr VstParamId kToneParam = 2;
constexpr VstParamId kDriveParam = 3;
constexpr VstParamId kGainParam = 4;
constexpr VstParamId kProgramParam = 5;
constexpr int kPresetCount = 5;
constexpr int kParamCount = 5;

constexpr std::int32_t kStateVersion = 1;
constexpr const char* kPluginName = "Nijimon Bell";
constexpr const char* kVendorName = "hergezod";
constexpr const char* kPluginUrl = "";
constexpr const char* kVendorEmail = "";

struct ParameterValues
{
    float bite = 0.32f;
    float decay = 0.24f;
    float tone = 0.34f;
    float drive = 0.38f;
    float gain = 0.76f;
};

struct Preset
{
    std::string_view name;
    ParameterValues values;
};

inline constexpr std::array<Preset, kPresetCount> kPresets {{
    { "MIDNIGHT FART", { 0.32f, 0.24f, 0.34f, 0.38f, 0.76f } },
    { "CARPET SALE", { 0.42f, 0.42f, 0.69f, 0.42f, 0.69f } },
    { "PIGEON JACUZZI", { 0.34f, 0.75f, 0.22f, 0.48f, 0.75f } },
    { "TACO DRIFT", { 0.61f, 0.84f, 0.37f, 0.65f, 0.72f } },
    { "SMOKE VOMIT", { 0.88f, 0.92f, 0.52f, 0.82f, 0.69f } }
}};

static_assert(kPresets[0].values.bite == 0.32f);
static_assert(kPresets[0].values.decay == 0.24f);
static_assert(kPresets[0].values.tone == 0.34f);
static_assert(kPresets[0].values.drive == 0.38f);
static_assert(kPresets[0].values.gain == 0.76f);

struct NativeState
{
    ParameterValues values {};
    std::int32_t programIndex = 0;
};

inline float clampUnit(float value)
{
    return std::clamp(value, 0.0f, 1.0f);
}

inline double sanitizeSampleRate(double sampleRate)
{
    return sampleRate > 1000.0 ? sampleRate : 48000.0;
}

inline bool isKnobParam(VstParamId tag)
{
    return tag <= kGainParam;
}

inline float* findParam(ParameterValues& values, VstParamId tag)
{
    switch (tag)
    {
        case kBiteParam: return &values.bite;
        case kDecayParam: return &values.decay;
        case kToneParam: return &values.tone;
        case kDriveParam: return &values.drive;
        case kGainParam: return &values.gain;
        default: break;
    }
    return nullptr;
}

inline const float* findParam(const ParameterValues& values, VstParamId tag)
{
    return findParam(const_cast<ParameterValues&>(values), tag);
}

inline int programIndexFromNormalized(double value)
{
    const int last = kPresetCount - 1;
    return std::clamp(static_cast<int>(std::round(clampUnit(static_cast<float>(value)) * last)),
                      0, last);
}

NativeState defaultState();
std::array<float, kParamCount> toArray(const NativeState& state);
void applyArray(NativeState& state, const std::array<float, kParamCount>& values);

bool writeState(Steinberg::IBStream* stream, const NativeState& state);
bool readState(Steinberg::IBStream* stream, NativeState& state);
}
