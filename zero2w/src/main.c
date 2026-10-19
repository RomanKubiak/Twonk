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
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--fullscreen") == 0) fullscreen = true;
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

    // Touch arrives as synthesized mouse events in logical coordinates, so the
    // same code works with a desktop mouse. No pointer on the touch panel.
    if (fullscreen) SDL_ShowCursor(SDL_DISABLE);

    int x = WINDOW_W / 2, y = WINDOW_H / 2;
    bool held = false;
    bool running = true;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) running = false;
            if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                held = true;
                x = ev.button.x;
                y = ev.button.y;
            }
            if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) held = false;
            if (ev.type == SDL_MOUSEMOTION && held) {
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
