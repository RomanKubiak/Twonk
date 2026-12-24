// MAME's endianness helper as necpriv.inc uses it. Lemus builds for little-endian hosts only.
#pragma once
#define NATIVE_ENDIAN_VALUE_LE_BE(le, be) (le)
