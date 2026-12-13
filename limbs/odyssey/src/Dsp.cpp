/// @file
/// @brief The per-sample DSP, built as one translation unit.
///
/// Voice::render calls into Osc, Env, Lfo, Filter and Drive for every sample.
/// Compiled separately those are real calls across translation units - and
/// with the Pico's softfp ABI every float argument and result goes through the
/// integer registers - which cost more than the arithmetic itself. Compiling
/// them together lets the compiler inline the lot and keep the signal in FPU
/// registers. (Link-time optimisation would do the same, but the SDK wraps
/// printf with -Wl,--wrap, which LTO cannot resolve.)
///
/// Each class still has its own .cpp; this file only decides how they are
/// compiled, and is the only one of them listed in CMakeLists.txt.
#include "Osc.cpp"     // NOLINT(bugprone-suspicious-include)
#include "Env.cpp"     // NOLINT(bugprone-suspicious-include)
#include "Lfo.cpp"     // NOLINT(bugprone-suspicious-include)
#include "Filter.cpp"  // NOLINT(bugprone-suspicious-include)
#include "Drive.cpp"   // NOLINT(bugprone-suspicious-include)
#include "Voice.cpp"   // NOLINT(bugprone-suspicious-include)
