// NEON SIEGE on the C2: the brain's game (brain/src/GAME/ArcadeGame.cpp, copied over by install.sh)
// run here and drawn over a shader that asks for it ("@game" in its source), into the frame the
// post effects read - so the game is one more picture for the VJ page. The touch screen plays it;
// its sounds are the brain's (/c2/sfx: the core's synth, on the GAME strip).
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

// a sound the game asks for: Sound's index (brain/src/GAME/ArcadeSynth.hpp), pan -1..1, pitch, gain
struct game_cue { int sound; float pan, pitch, gain; };

// The drawing program. 0 on success, else -1 (g_gl_error-like text in @p error).
int game_init(char *error, int size);
// One frame: the world @p dt seconds on, drawn into the bound framebuffer (@p w x @p h pixels).
// The finger: @p x, @p y 0..1 (y up), @p down while on the glass, @p landed when it just touched.
// @p tri is the full-screen triangle the other passes draw with (attribute 0 is pointed back at it).
void game_frame(float dt, int w, int h, float x, float y, int down, int landed, const float *tri);
// The sounds asked for since the last call, at most @p max. @return how many.
int game_take_cues(struct game_cue *out, int max);
// The shader switched away: back to the title, the demo off.
void game_leave(void);

#ifdef __cplusplus
}
#endif
