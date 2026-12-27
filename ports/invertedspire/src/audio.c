/* Sound: each tune in three layers (the air of the place, the band, and drums for danger) blended as
 * you play, and the effects with their echo. Under water everything closes over. */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "port.h"
#include "ima.h"

#define RATE 44100
#define HEAD 20           /* bytes before a tune's codes */

typedef struct { uint8_t *bed, *band, *rush; int frames; Ima top[5]; } Tune;     /* packed: see tools/invertedspire */
static Tune tunes[7];
typedef struct { int16_t *x; int n; } Clip;
static Clip clips[SFX_COUNT];
typedef struct { const Clip *c; uint32_t pos, step; int vol, wait; } Voice;    /* pos, step: 16.16 */
static Voice voices[8];
static SDL_AudioDeviceID dev;
static volatile int want_tune, want_bed = 256, want_band = 256, want_danger, want_muffle;

static void *load(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = SDL_malloc(*n ? *n : 1);
    if (p && fread(p, 1, *n, f) != *n) { SDL_free(p); p = NULL; }
    fclose(f);
    return p;
}

/* the effects are IMA ADPCM with their starting state in front, as the DS played them */
static Clip decode(const uint8_t *d, size_t n)
{
    Clip c = { SDL_malloc((n - 4) * 4 + 4), (int)(n - 4) * 2 };
    Ima st = { (int16_t)(d[0] | d[1] << 8), d[2] };
    for (int i = 0; i < c.n; i++) c.x[i] = ima_decode(&st, d[4 + i / 2] >> ((i & 1) * 4) & 15);
    return c;
}

static inline int toward(int v, int goal, int step) { return v < goal - step ? v + step : v > goal + step ? v - step : goal; }

static void fill(void *user, Uint8 *stream, int bytes)
{
    (void)user;
    static int playing = -1, pos, fade, bed, band, danger, muffle;           /* levels are 16.16 of 0..256 */
    static Ima bl, br, kl, kr, drums;
    static float low_l, low_r;
    int16_t *out = (int16_t *)stream;
    for (int i = 0; i < bytes / 4; i++) {
        /* a change of chamber: the old tune sinks, the new one begins */
        fade = toward(fade, playing == want_tune ? 1 << 16 : 0, 2);
        if (playing != want_tune && !fade) { playing = want_tune; pos = 0; danger = 0; }
        bed = toward(bed, want_bed << 16, 220);                   /* about two seconds, end to end */
        band = toward(band, want_band << 16, 220);
        danger = toward(danger, want_danger << 16, 600);
        muffle = toward(muffle, want_muffle << 16, 1500);
        float l = 0, r = 0;
        if (playing >= 0 && tunes[playing].frames) {
            const Tune *t = &tunes[playing];
            if (!pos) { bl = t->top[0]; br = t->top[1]; kl = t->top[2]; kr = t->top[3]; drums = t->top[4]; }
            int a = ima_decode(&bl, t->bed[pos] & 15), b = ima_decode(&br, t->bed[pos] >> 4);
            int c = ima_decode(&kl, t->band[pos] & 15), d = ima_decode(&kr, t->band[pos] >> 4);
            int e = ima_decode(&drums, t->rush[pos / 2] >> ((pos & 1) * 4) & 15);
            float x = (bed >> 16) / 256.f, y = (band >> 16) / 256.f, z = (danger >> 16) / 256.f, f = fade / 65536.f;
            l = (a * x + c * y + e * z) * f;
            r = (b * x + d * y + e * z) * f;
            if (++pos >= t->frames) pos = 0;
        }
        for (int v = 0; v < 8; v++) {
            Voice *s = &voices[v];
            if (!s->c) continue;
            if (s->wait) { s->wait--; continue; }
            int k = s->pos >> 16;
            if (k >= s->c->n - 1) { s->c = NULL; continue; }
            int f = (s->pos >> 8) & 255;
            int x = ((s->c->x[k] * (256 - f) + s->c->x[k + 1] * f) >> 8) * s->vol >> 8;
            l += x; r += x;
            s->pos += s->step;
        }
        float open = 1 - .93f * ((muffle >> 16) / 256.f);            /* under water */
        low_l += (l - low_l) * open;
        low_r += (r - low_r) * open;
        float o[2] = { low_l, low_r };
        for (int c = 0; c < 2; c++) {                               /* a soft ceiling */
            float v = o[c] / 32768.f, a = v < 0 ? -v : v;
            if (a > .75f) { a = .75f + .25f * (a - .75f) / (a - .75f + .25f); v = v < 0 ? -a : a; }
            out[i * 2 + c] = (int16_t)(v * 32767);
        }
    }
}

void sfx(int id)
{
    static const uint8_t loud[SFX_COUNT] = { 40, 50, 50, 50, 60, 110, 55, 85, 90, 30, 30, 50, 100, 45 };
    static uint32_t last[SFX_COUNT];
    if (!dev || !clips[id].x) return;
    uint32_t now = SDL_GetTicks();
    if (last[id] && now - last[id] < 40) return;
    last[id] = now;
    SDL_LockAudioDevice(dev);
    int rate = 22050 * (80 + rndn(9)) / 100;                  /* low, as if from further down */
    int free_v = 0;
    for (int v = 0; v < 8; v++) if (!voices[v].c) { free_v = v; break; }
    voices[free_v] = (Voice){ &clips[id], 0, (uint32_t)(((uint64_t)rate << 16) / RATE), loud[id], 0 };
    for (int v = 0; v < 8; v++)
        if (!voices[v].c) {                                   /* and the answer */
            voices[v] = (Voice){ &clips[id], 0, (uint32_t)(((uint64_t)rate * 15 / 16 << 16) / RATE), loud[id] / 3, RATE / 4 };
            break;
        }
    SDL_UnlockAudioDevice(dev);
}

bool audio_init(void)
{
    static const char *const names[SFX_COUNT] = { "spark", "ember", "water", "acid", "zap", "boom", "hit", "kill",
                                                  "hurt", "jump", "bore", "splash", "die", "ui" };
    char path[64];
    size_t n;
    for (int i = 0; i < SFX_COUNT; i++) {
        snprintf(path, sizeof path, "assets/sfx/sfx_%s.bin", names[i]);
        uint8_t *d = load(path, &n);
        if (d && n > 4) clips[i] = decode(d, n);
        SDL_free(d);
    }
    static const char *const layer[3] = { "bed", "band", "rush" };
    for (int i = 0; i < 7; i++) {
        uint8_t *p[3];
        size_t got[3] = { 0 };
        for (int m = 0; m < 3; m++) {
            snprintf(path, sizeof path, "assets/music/%d.%s", i, layer[m]);
            p[m] = load(path, &got[m]);
        }
        if (!p[0] || !p[1] || !p[2] || got[0] < HEAD || got[1] < HEAD || got[2] < HEAD) continue;
        int frames = (int)(got[0] - HEAD);
        if ((int)(got[1] - HEAD) < frames) frames = (int)(got[1] - HEAD);
        if ((int)(got[2] - HEAD) * 2 < frames) frames = (int)(got[2] - HEAD) * 2;
        Tune *t = &tunes[i];
        *t = (Tune){ .bed = p[0] + HEAD, .band = p[1] + HEAD, .rush = p[2] + HEAD, .frames = frames };
        for (int m = 0; m < 3; m++) {                             /* where each layer's decoder starts */
            const int32_t *h = (const int32_t *)p[m];
            if (m < 2) { t->top[m * 2] = (Ima){ h[1], h[2] }; t->top[m * 2 + 1] = (Ima){ h[3], h[4] }; }
            else t->top[4] = (Ima){ h[1], h[2] };
        }
    }
    SDL_AudioSpec spec = { .freq = RATE, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024, .callback = fill };
    dev = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    if (dev) SDL_PauseAudioDevice(dev, 0);
    return dev != 0;
}

void audio_music(int tune, int bed, int band, int danger, int muffle)
{
    want_tune = tune;
    want_bed = bed;
    want_band = band;
    want_danger = danger;
    want_muffle = muffle;
}
