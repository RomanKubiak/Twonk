// Shim: JUCE includes <pluginterfaces/vst2.x/aeffect.h> inside namespace Vst2.
// LSP's vst2.h declares the same names in one file, except that it calls
// AEffect's two reserved pointers __pad1/__pad2 where Steinberg (and JUCE)
// say resvd1/resvd2.
#pragma once
#define __pad1 resvd1
#define __pad2 resvd2
#include "vst2.h"
#undef __pad1
#undef __pad2
