// miniaudio implementation translation unit. The backend restriction (ALSA only) and the MA_NO_*
// trims are set as PUBLIC compile definitions in CMakeLists so this unit and every unit that
// includes miniaudio.h agree on the ma_device/ma_context layout.
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
