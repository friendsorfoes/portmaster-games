/* Wallball: keep the ball in play against three walls. */
#include <SDL.h>
#include <stdlib.h>
#include "gfx.h"

static uint32_t cv[SCREEN_W * SCREEN_H];

int main(void)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("Wallball", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       640, 480, SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888,
                             SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H) : NULL;
    if (!tex) {
        SDL_Log("video setup: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_RenderSetLogicalSize(ren, SCREEN_W, SCREEN_H);
    SDL_ShowCursor(SDL_DISABLE);

    SDL_GameController *pad = NULL;
    const char *limit = getenv("GAME_MAX_FRAMES");      /* for automated tests */
    int max_frames = limit ? atoi(limit) : 0, frame = 0, running = 1;
    int px = 136, x = 160, y = 60, dx = 2, dy = 2, score = 0, best = 0, lives = 3;
    Uint64 next = SDL_GetTicks64();

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e.cdevice.which);
            if (e.type == SDL_CONTROLLERDEVICEREMOVED && pad &&
                e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                SDL_GameControllerClose(pad);
                pad = NULL;
            }
        }
        const Uint8 *key = SDL_GetKeyboardState(NULL);
#define PAD(b) (pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_##b))
        int left = key[SDL_SCANCODE_LEFT] || PAD(DPAD_LEFT);
        int right = key[SDL_SCANCODE_RIGHT] || PAD(DPAD_RIGHT);
        int a = key[SDL_SCANCODE_SPACE] || PAD(A);
        if (key[SDL_SCANCODE_ESCAPE] || (PAD(START) && PAD(BACK))) running = 0;

        if (lives) {
            if (left)  px -= 4;
            if (right) px += 4;
            if (px < 0) px = 0;
            if (px > SCREEN_W - 48) px = SCREEN_W - 48;
            x += dx; y += dy;
            if (x < 0 || x > SCREEN_W - 6) { dx = -dx; x += dx; }
            if (y < 20) { dy = -dy; y += dy; }
            if (dy > 0 && y >= 216 && y <= 222 && x > px - 6 && x < px + 48) {
                dy = -dy;
                score++;
                if (score > best) best = score;
                if (score % 5 == 0 && dy > -5) { dy--; dx += dx > 0 ? 1 : -1; }
            }
            if (y > SCREEN_H) {
                lives--;
                x = 160; y = 60; dx = 2; dy = 2;
            }
        } else if (a) {
            lives = 3; score = 0;
        }

        rect(cv, 0, 0, SCREEN_W, SCREEN_H, 0x081820);
        text(cv, 8, 6, "SCORE", 1, 0x80A0B0);  number(cv, 46, 6, (unsigned)score, 1, 0xFFFFFF);
        text(cv, 120, 6, "BEST", 1, 0x80A0B0); number(cv, 152, 6, (unsigned)best, 1, 0xFFFFFF);
        text(cv, 250, 6, "BALLS", 1, 0x80A0B0); number(cv, 288, 6, (unsigned)lives, 1, 0xFFFFFF);
        rect(cv, px, 222, 48, 6, 0x40E0C0);
        rect(cv, x, y, 6, 6, 0xFFE060);
        if (!lives) text(cv, 70, 110, "GAME OVER - A", 2, 0xFF7060);

        SDL_UpdateTexture(tex, NULL, cv, SCREEN_W * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);

        if (max_frames && ++frame >= max_frames) {      /* dump the last frame */
            const char *shot = getenv("GAME_SCREENSHOT");
            if (shot) {
                SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(cv, SCREEN_W, SCREEN_H, 32,
                                     SCREEN_W * 4, SDL_PIXELFORMAT_RGB888);
                SDL_SaveBMP(s, shot);
                SDL_FreeSurface(s);
            }
            running = 0;
        }
        SDL_RenderPresent(ren);

        next += 16;                                     /* ~60 Hz even without vsync */
        Uint64 now = SDL_GetTicks64();
        if (next > now) SDL_Delay((Uint32)(next - now)); else next = now;
    }
    if (pad) SDL_GameControllerClose(pad);
    SDL_Quit();
    return 0;
}
