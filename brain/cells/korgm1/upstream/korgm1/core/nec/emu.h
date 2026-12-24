// The few MAME types the ported NEC core needs (see nec.h).
#ifndef LEMUS_KORGM1_NEC_EMU_H
#define LEMUS_KORGM1_NEC_EMU_H

#pragma once

#include <cstdint>
#include <cstring>

namespace korgm1 {
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using s8 = int8_t;
using s16 = int16_t;
using s32 = int32_t;
using offs_t = uint32_t;
}

#ifndef CLEAR_LINE
#define CLEAR_LINE 0
#define ASSERT_LINE 1
#endif

#endif
