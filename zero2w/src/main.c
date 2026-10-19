#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <SDL.h>

// 7" 1024x600 HDMI touch panel, ~6.7 px/mm
#define WINDOW_W 1024
#define WINDOW_H 600

// Smallest touchable thing: ~15 mm, sized for big fingers. Keep at least
// TOUCH_GAP between neighbouring targets.
#define TOUCH_TARGET 96
#define TOUCH_GAP 16

int main(int argc, char *argv[]) {
    bool fullscreen = false;
    bool debug_input = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--fullscreen") == 0) fullscreen = true;
        if (strcmp(argv[i], "--debug-input") == 0) debug_input = true;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }

    Uint32 flags = fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0;
    SDL_Window *win = SDL_CreateWindow("groovecan", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       WINDOW_W, WINDOW_H, flags);
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    // Fixed logical resolution, scaled to whatever display is attached
    SDL_RenderSetLogicalSize(ren, WINDOW_W, WINDOW_H);

    printf("groovecan zero2w: SDL %d.%d.%d, video driver %s\n",
           SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL, SDL_GetCurrentVideoDriver());
    printf("touch devices: %d\n", SDL_GetNumTouchDevices());
    fflush(stdout);

    // Touch comes in as SDL_FINGER* events (KMSDRM does not synthesize mouse
    // events from it). The mouse path is kept for desktop testing; mouse events
    // synthesized from touch are ignored so a touch is not handled twice.
    // No pointer on the touch panel.
    if (fullscreen) SDL_ShowCursor(SDL_DISABLE);

    int x = WINDOW_W / 2, y = WINDOW_H / 2;
    bool held = false;
    bool running = true;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (debug_input) {
                if (ev.type == SDL_FINGERDOWN || ev.type == SDL_FINGERUP || ev.type == SDL_FINGERMOTION)
                    printf("finger %#x id=%lld x=%.3f y=%.3f\n", ev.type, (long long)ev.tfinger.fingerId,
                           ev.tfinger.x, ev.tfinger.y);
                if (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP)
                    printf("mouse %#x button=%d x=%d y=%d\n", ev.type, ev.button.button, ev.button.x, ev.button.y);
                fflush(stdout);
            }
            if (ev.type == SDL_QUIT) running = false;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) running = false;
            // Finger coordinates are normalized 0..1 over the logical canvas
            if (ev.type == SDL_FINGERDOWN || ev.type == SDL_FINGERMOTION) {
                held = true;
                x = (int)(ev.tfinger.x * WINDOW_W);
                y = (int)(ev.tfinger.y * WINDOW_H);
            }
            if (ev.type == SDL_FINGERUP) held = false;
            if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.which != SDL_TOUCH_MOUSEID &&
                ev.button.button == SDL_BUTTON_LEFT) {
                held = true;
                x = ev.button.x;
                y = ev.button.y;
            }
            if (ev.type == SDL_MOUSEBUTTONUP && ev.button.which != SDL_TOUCH_MOUSEID &&
                ev.button.button == SDL_BUTTON_LEFT)
                held = false;
            if (ev.type == SDL_MOUSEMOTION && ev.motion.which != SDL_TOUCH_MOUSEID && held) {
                x = ev.motion.x;
                y = ev.motion.y;
            }
        }

        SDL_SetRenderDrawColor(ren, 16, 16, 24, 255);
        SDL_RenderClear(ren);
        if (held) SDL_SetRenderDrawColor(ren, 255, 210, 80, 255);
        else SDL_SetRenderDrawColor(ren, 255, 160, 0, 255);
        SDL_Rect r = { x - TOUCH_TARGET / 2, y - TOUCH_TARGET / 2, TOUCH_TARGET, TOUCH_TARGET };
        SDL_RenderFillRect(ren, &r);
        SDL_RenderPresent(ren);
    }

    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
