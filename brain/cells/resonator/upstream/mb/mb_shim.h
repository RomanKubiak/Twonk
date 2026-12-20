// Forced into every upstream translation unit by CMakeLists.txt.
//
// We build with TEST defined so stmlib uses its portable code instead of
// ARM assembly. TEST also turns on a few debug printf calls in the DSP,
// which must never run on a plugin's audio thread, so they are compiled
// out here rather than by editing the upstream files.
#pragma once
#include <cstdio>
#define printf(...) ((void)0)
