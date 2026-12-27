/* The handheld layer: a window, a controller, a save file and a steady sixty steps a second.
 * --shots DIR  plays a short scripted visit and saves pictures (for testing without a screen). */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "game.h"
#include "port.h"

#define SAVE_FILE "spire.dat"
static uint32_t frame_buffer[OUT_W * OUT_H];

static bool load_save(void)
{
    FILE *f = fopen(SAVE_FILE, "rb");
    if (!f) return false;
    bool ok = fread(&S, sizeof S, 1, f) == 1;
    fclose(f);
    return ok;
}
static void keep(bool now)
{
    static int wait;
    if (wait) wait--;
    if (!save_wanted || (wait && !now)) return;
    FILE *f = fopen(SAVE_FILE ".new", "wb");
    if (f) {
        fwrite(&S, sizeof S, 1, f);
        fclose(f);
        rename(SAVE_FILE ".new", SAVE_FILE);
    }
    save_wanted = false;
    wait = 90;
}
static void read_clock(void)
{
    time_t now = time(NULL);
    const struct tm *t = localtime(&now);
    night = t && (t->tm_hour >= 19 || t->tm_hour < 6);
}

/* the music follows you about */
static void score(void)
{
    int tune = state == ST_TITLE ? 0 : state == ST_END ? 6 : 1 + S.room / MAPW;
    int bed = 256, band = 256, danger = 0, muffle = 0;
    if (state == ST_PAUSE || book.open) { band = 0; bed = 220; }             /* only the air of the place */
    else if (state == ST_PLAY) {
        if (rooms[S.room].dark) band = 90;                                    /* in the dark the players hang back */
        if (story) band = band > 130 ? 130 : band;                            /* someone is speaking */
        if (game_intensity() >= 1) { danger = 256; band = 256; }
        int x = P.x >> 8, y = (P.y >> 8) - 6;
        if (inside(x, y) && is_liquid(mat[y][x])) muffle = 256;
    }
    audio_music(tune, bed, band, danger, muffle);
}

/* ------------------------------------------------------------------ the book, worked with buttons */
static void press_book(int down)
{
    int *c = &book.cursor[tab];
    if (down & (B_LEFT | B_RIGHT | B_UP | B_DOWN)) sfx(SFX_UI);
    if (down & (B_SWAP | B_DRINK)) {
        tab = (tab + (down & B_DRINK ? 1 : TAB_COUNT - 1)) % TAB_COUNT;
        pick = -1;
        story = 0;
        sfx(SFX_UI);
        return;
    }
    if (down & (B_JUMP | B_START)) { book.open = false; pick = -1; story = 0; return; }
    if (tab == TAB_FLASKS) {
        if (down & B_LEFT) *c = *c < 4 ? (*c + 3) % 4 : 4 + (*c - 4 + R_COUNT - 1) % R_COUNT;
        if (down & B_RIGHT) *c = *c < 4 ? (*c + 1) % 4 : 4 + (*c - 4 + 1) % R_COUNT;
        if (down & (B_UP | B_DOWN)) *c = *c < 4 ? 4 + *c : (*c - 4) % 4;
        if (down & B_USE) {
            if (*c < 4) game_touch(FLASK_X + *c * FLASK_W + 5, FLASK_Y + 5);
            else game_touch(74 + (*c - 4) * 20 + 3, 100);
        }
    } else if (tab == TAB_MAP) {
        int x = *c % MAPW, y = *c / MAPW;
        if (down & B_LEFT) x = (x + MAPW - 1) % MAPW;
        if (down & B_RIGHT) x = (x + 1) % MAPW;
        if (down & B_UP) y = (y + MAPH - 1) % MAPH;
        if (down & B_DOWN) y = (y + 1) % MAPH;
        *c = y * MAPW + x;
        if (down & B_USE) {
            int was = S.room;
            game_touch(28 + x * 40 + 3, 24 + y * 15 + 3);
            if (S.room != was) book.open = false;
        }
    } else if (down & B_USE)
        game_touch(10, 50);
}

static void step(int held, int down)
{
    static int last_read;
    if (++last_read > 500) { read_clock(); last_read = 0; }
    Input in = { held, down, 0, 0 };
    if (book.open) press_book(down);
    else game_update(&in);
    score();
    keep(false);
}

static void open_book(void)
{
    if (state != ST_PLAY) return;
    book.open = true;
    book.cursor[TAB_FLASKS] = S.cur;
    book.cursor[TAB_MAP] = S.room;
    pick = -1;
    sfx(SFX_UI);
}

/* ------------------------------------------------------------------ a scripted visit, for testing */
static void save_bmp(const char *dir, const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.bmp", dir, name);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(frame_buffer, OUT_W, OUT_H, 32, OUT_W * 4, SDL_PIXELFORMAT_ARGB8888);
    SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
}
static void run(int n, int held)
{
    for (int i = 0; i < n; i++) { step(held, 0); render_frame(frame_buffer); }
}
static int shots(const char *dir)
{
    game_init(1234, false);
    run(90, 0); save_bmp(dir, "title");
    step(B_START, B_START); run(120, 0); save_bmp(dir, "start");
    run(50, B_RIGHT); save_bmp(dir, "walk");
    open_book(); run(2, 0); save_bmp(dir, "book");
    tab = TAB_MAP; run(1, 0); save_bmp(dir, "map");
    tab = TAB_BOOK; S.known_recipes = 5; run(1, 0); save_bmp(dir, "alchemy");
    tab = TAB_WONDERS; run(1, 0); save_bmp(dir, "wonders");
    book.open = false;
    /* work the book with the buttons alone */
    tab = TAB_FLASKS;
    open_book();
    step(B_DRINK, B_DRINK); step(0, 0);
    printf("R1 turns to tab %d (want %d)\n", tab, TAB_MAP);
    step(B_SWAP, B_SWAP); step(B_RIGHT, B_RIGHT); step(0, 0); step(B_USE, B_USE);
    printf("cursor %d, chosen %d (want 1, -1: only one flask)\n", book.cursor[TAB_FLASKS], pick);
    step(B_JUMP, B_JUMP);
    printf("book open %d (want 0)\n", book.open);
    int want[] = { N_GIANT, N_MOTH, N_FROG, N_CLERK }, got = 0;
    for (int w = 0; w < 4; w++)
        for (int r = 0; r < NROOM; r++) {
            enter_room(r, 128, 100);
            int k = -1;
            for (int i = 0; i < NITEM; i++) if (items[i].on && items[i].type == T_NPC && items[i].arg == want[w]) k = i;
            if (k < 0) continue;
            enter_room(r, items[k].x + 20, items[k].y - 2);
            run(100, 0);
            char name[16];
            snprintf(name, sizeof name, "room%d", got++);
            save_bmp(dir, name);
            if (w == 3) {
                for (int i = 0; i < NITEM; i++) if (items[i].on && items[i].type == T_NPC) {
                    P.x = items[i].x << 8; P.y = items[i].y << 8; run(5, 0); step(B_USE, B_USE); run(30, 0);
                    save_bmp(dir, "speak");
                    break;
                }
            }
            break;
        }
    for (int r = 0; r < NROOM; r++)
        if (rooms[r].dark) { enter_room(r, 128, 100); run(150, 0); save_bmp(dir, "dark"); break; }
    /* how long does a frame take while walking about? */
    Uint64 t0 = SDL_GetPerformanceCounter();
    for (int i = 0; i < 1800; i++) {
        int held = (i / 90) & 1 ? B_LEFT : B_RIGHT;
        if (i % 40 < 12) held |= B_JUMP;
        step(held, i % 40 == 0 ? B_JUMP : 0);
        render_frame(frame_buffer);
    }
    printf("average frame: %.2f ms\n", (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency() / 1800);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "--shots")) {
        SDL_Init(SDL_INIT_TIMER);
        if (!render_init("assets/art.bin")) return 1;
        return shots(argv[2]);
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) &&
        SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    if (!render_init("assets/art.bin")) { fprintf(stderr, "assets/art.bin is missing\n"); return 1; }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    SDL_Window *win = SDL_CreateWindow("The Inverted Spire", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, OUT_W * 2, OUT_H * 2,
                                       getenv("SPIRE_WINDOW") ? SDL_WINDOW_RESIZABLE : SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren && win) ren = SDL_CreateRenderer(win, -1, 0);
    if (!ren) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(ren, OUT_W, OUT_H);
    SDL_ShowCursor(SDL_DISABLE);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, OUT_W, OUT_H);
    audio_init();
    SDL_GameController *pad = NULL;
    for (int i = 0; i < SDL_NumJoysticks() && !pad; i++)
        if (SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i);

    bool saved = load_save();
    read_clock();
    game_init(0xC1DE5EEDu ^ (uint32_t)time(NULL), saved);

    static const struct { int button, bit; } buttons[] = {
        { SDL_CONTROLLER_BUTTON_DPAD_LEFT, B_LEFT }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, B_RIGHT },
        { SDL_CONTROLLER_BUTTON_DPAD_UP, B_UP }, { SDL_CONTROLLER_BUTTON_DPAD_DOWN, B_DOWN },
        { SDL_CONTROLLER_BUTTON_B, B_JUMP }, { SDL_CONTROLLER_BUTTON_A, B_USE }, { SDL_CONTROLLER_BUTTON_Y, B_SCOOP },
        { SDL_CONTROLLER_BUTTON_X, B_POUR }, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, B_DRINK },
        { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, B_SWAP }, { SDL_CONTROLLER_BUTTON_START, B_START } };
    static const struct { SDL_Scancode key; int bit; } keys[] = {
        { SDL_SCANCODE_LEFT, B_LEFT }, { SDL_SCANCODE_RIGHT, B_RIGHT }, { SDL_SCANCODE_UP, B_UP },
        { SDL_SCANCODE_DOWN, B_DOWN }, { SDL_SCANCODE_Z, B_JUMP }, { SDL_SCANCODE_X, B_USE }, { SDL_SCANCODE_A, B_SCOOP },
        { SDL_SCANCODE_S, B_POUR }, { SDL_SCANCODE_D, B_DRINK }, { SDL_SCANCODE_C, B_SWAP }, { SDL_SCANCODE_RETURN, B_START } };

    bool swap_ab = access("swap_ab", F_OK) == 0;              /* for pads that name A and B the other way */
    int before = 0;
    bool quit = false, book_before = false;
    Uint64 last = SDL_GetPerformanceCounter(), freq = SDL_GetPerformanceFrequency();
    double owed = 1.0 / 60;
    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit = true;
            if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e.cdevice.which);
            if (!pad && e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) quit = true;
        }
        const Uint8 *ks = SDL_GetKeyboardState(NULL);
        int held = 0;
        bool want_book = !pad && ks[SDL_SCANCODE_TAB];
        for (unsigned i = 0; i < sizeof keys / sizeof *keys; i++) if (!pad && ks[keys[i].key]) held |= keys[i].bit;
        if (pad) {
            for (unsigned i = 0; i < sizeof buttons / sizeof *buttons; i++)
                if (SDL_GameControllerGetButton(pad, buttons[i].button)) {
                    int bit = buttons[i].bit;
                    if (swap_ab && (bit == B_JUMP || bit == B_USE)) bit ^= B_JUMP | B_USE;
                    held |= bit;
                }
            int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
            int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
            if (x < -12000) held |= B_LEFT;
            if (x > 12000) held |= B_RIGHT;
            if (y < -16000) held |= B_UP;
            if (y > 16000) held |= B_DOWN;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK)) {
                want_book = true;
                if (held & B_START) quit = true;                    /* Select + Start leaves */
            }
        }

        Uint64 now = SDL_GetPerformanceCounter();
        owed += (double)(now - last) / freq;
        last = now;
        if (owed > 4.0 / 60) owed = 4.0 / 60;
        int steps = 0;
        while (owed >= 1.0 / 60 - .001) {
            owed -= 1.0 / 60;
            if (want_book && !book_before) {
                if (book.open) book.open = false;
                else open_book();
            }
            book_before = want_book;
            step(held, held & ~before);
            before = held;
            steps++;
        }
        if (!steps) { SDL_Delay(2); continue; }
        render_frame(frame_buffer);
        SDL_UpdateTexture(tex, NULL, frame_buffer, OUT_W * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
    }
    save_wanted = true;
    keep(true);
    SDL_Quit();
    return 0;
}
