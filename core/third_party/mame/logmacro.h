// groovecan: MAME's logging macros, silent (see mame_shim.h)
#pragma once
#define LOG_GENERAL (1U << 0)
#define LOGMASKED(mask, ...) do {} while (0)
#define LOG(...) do {} while (0)
