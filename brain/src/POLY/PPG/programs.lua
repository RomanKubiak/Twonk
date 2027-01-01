-- The hundred factory programs, which have numbers and no names: the wavetable of each, how it speaks, and its
-- keyboard mode. EMPTY: what the instrument left the factory with there is no sound; TOUCH: silent until a key is pressed on.
local programs = {
  { 15, "HELD", 0 }, { 30, "HELD", 0 }, { 8, "PLUCK", 0 }, { 8, "HELD", 0 }, { 0, "PLUCK", 0 },
  { 24, "KEY", 0 }, { 4, "HELD", 0 }, { 8, "PLUCK", 0 }, { 0, "PLUCK", 0 }, { 26, "HELD", 0 },
  { 31, "PLUCK", 0 }, { 24, "KEY", 0 }, { 24, "PLUCK", 0 }, { 13, "HELD", 0 }, { 28, "KEY", 0 },
  { 5, "PLUCK", 0 }, { 18, "HELD", 0 }, { 23, "KEY", 0 }, { 20, "HELD", 1 }, { 15, "HELD", 0 },
  { 0, "HELD", 0 }, { 28, "HELD", 0 }, { 14, "HELD", 0 }, { 28, "HELD", 0 }, { 28, "HELD", 0 },
  { 27, "HELD", 0 }, { 9, "PLUCK", 0 }, { 28, "KEY", 0 }, { 31, "HELD", 2 }, { 20, "HELD", 0 },
  { 4, "HELD", 0 }, { 24, "HELD", 0 }, { 4, "HELD", 1 }, { 0, "PLUCK", 0 }, { 20, "HELD", 0 },
  { 2, "PLUCK", 1 }, { 2, "PLUCK", 0 }, { 29, "KEY", 0 }, { 0, "HELD", 0 }, { 13, "HELD", 0 },
  { 31, "HELD", 0 }, { 26, "KEY", 0 }, { 26, "HELD", 0 }, { 6, "HELD", 0 }, { 7, "HELD", 0 },
  { 26, "HELD", 1 }, { 26, "HELD", 1 }, { 26, "HELD", 1 }, { 3, "HELD", 0 }, { 3, "HELD", 0 },
  { 16, "HELD", 0 }, { 29, "TOUCH", 0 }, { 31, "SWELL", 0 }, { 29, "TOUCH", 1 }, { 29, "HELD", 0 },
  { 29, "HELD", 0 }, { 28, "HELD", 1 }, { 15, "HELD", 0 }, { 10, "HELD", 0 }, { 13, "HELD", 3 },
  { 20, "HELD", 1 }, { 20, "HELD", 1 }, { 14, "HELD", 0 }, { 14, "HELD", 0 }, { 14, "HELD", 0 },
  { 24, "HELD", 0 }, { 24, "PLUCK", 0 }, { 14, "HELD", 0 }, { 18, "PLUCK", 1 }, { 18, "HELD", 0 },
  { 27, "HELD", 0 }, { 27, "HELD", 1 }, { 27, "SWELL", 0 }, { 27, "SWELL", 1 }, { 14, "HELD", 0 },
  { 17, "HELD", 0 }, { 25, "HELD", 0 }, { 16, "SWELL", 0 }, { 16, "SWELL", 0 }, { 26, "KEY", 0 },
  { 0, "HELD", 0 }, { 31, "HELD", 1 }, { 31, "SWELL", 1 }, { 25, "PLUCK", 0 }, { 20, "PLUCK", 0 },
  { 25, "PLUCK", 0 }, { 0, "HELD", 0 }, { 30, "EMPTY", 0 }, { 5, "EMPTY", 1 }, { 0, "EMPTY", 0 },
  { 0, "EMPTY", 0 }, { 3, "SWELL", 1 }, { 0, "EMPTY", 0 }, { 17, "EMPTY", 1 }, { 0, "EMPTY", 0 },
  { 0, "EMPTY", 0 }, { 3, "EMPTY", 3 }, { 0, "EMPTY", 0 }, { 27, "EMPTY", 1 }, { 29, "HELD", 0 },
}
