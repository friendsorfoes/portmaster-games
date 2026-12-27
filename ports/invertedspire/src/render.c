/* The picture: a 320x240 frame built from pre-rendered art. A cell of the cave is 2.5 pixels, so the game's
 * 128x96 view fills the screen exactly. Layers: far wall, cave, figures, light, then words. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "art.h"
#include "port.h"

#define CELL 2.5f
#define CELL_AT(c) ((c) * 5 / 2)        /* first pixel of a cell */
#define CW_PX CELL_AT(WW)
#define CH_PX CELL_AT(WH)
#define RGB(r, g, b) (0xff000000u | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))

Book book;

typedef struct { char name[16]; int frames, w, h, ox, oy; uint8_t *px; } Img;
static Img imgs[64];
static int nimg;
static Img *im_wick, *im_sexton, *im_moth, *im_clerk, *im_frog, *im_giant, *im_clock, *im_ghost, *im_spore,
    *im_snuffer, *im_asleep, *im_stars, *im_page, *im_ember, *im_font, *im_lantern, *im_grave, *im_lock, *im_bell,
    *im_flask, *im_relic, *im_spire, *im_sconce, *im_the, *im_word, *im_morning, *im_rekindled, *im_paused,
    *im_far[6], *im_mid[6], *im_tex[6];

static uint32_t *fb;
static uint32_t cave[CH_PX][CW_PX];             /* premultiplied ARGB */
static uint8_t shown[WH][WW];
static float vx, vy;                            /* the smoothed eye, in pixels */

static Img *find(const char *n)
{
    for (int i = 0; i < nimg; i++) if (!strcmp(imgs[i].name, n)) return &imgs[i];
    fprintf(stderr, "missing art: %s\n", n);
    exit(1);
}
bool render_init(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    while (nimg < 64 && fread(imgs[nimg].name, 16, 1, f) == 1) {
        int32_t v[5];
        if (fread(v, 4, 5, f) != 5) break;
        Img *i = &imgs[nimg++];
        i->frames = v[0]; i->w = v[1]; i->h = v[2]; i->ox = v[3]; i->oy = v[4];
        size_t n = (size_t)i->frames * i->w * i->h * 4;
        i->px = malloc(n);
        if (fread(i->px, 1, n, f) != n) return false;
    }
    fclose(f);
#define G(x) im_##x = find(#x)
    G(wick); G(sexton); G(moth); G(clerk); G(frog); G(giant); G(clock); G(ghost); G(spore); G(snuffer); G(asleep);
    G(stars); G(page); G(ember); G(font); G(lantern); G(grave); G(lock); G(bell); G(flask); G(relic); G(spire); G(sconce);
    im_the = find("w_the"); im_word = find("w_spire"); im_morning = find("w_morning"); im_rekindled = find("w_rekindled");
    im_paused = find("w_paused");
    for (int i = 0; i < 6; i++) {
        char n[8];
        snprintf(n, sizeof n, "far%d", i); im_far[i] = find(n);
        snprintf(n, sizeof n, "mid%d", i); im_mid[i] = find(n);
    }
    static const char *const tex[6] = { "tx_rock", "tx_dirt", "tx_bed", "tx_sand", "tx_brick", "tx_wood" };
    for (int i = 0; i < 6; i++) im_tex[i] = find(tex[i]);
    memset(shown, 255, sizeof shown);
    return true;
}

/* ------------------------------------------------------------------ the cave picture */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline int cell(int x, int y) { return inside(x, y) ? mat[y][x] : M_ROCK; }

static const uint8_t liquid_rgb[M_COUNT][3] = {
    [M_WATER] = { 40, 104, 160 }, [M_OIL] = { 120, 94, 28 }, [M_BLOOD] = { 150, 24, 62 }, [M_SLUDGE] = { 86, 66, 46 },
    [M_VITRIOL] = { 88, 176, 72 }, [M_MOON] = { 186, 214, 224 }, [M_QUICK] = { 150, 160, 172 }, [M_HONEY] = { 222, 160, 52 },
    [M_INK] = { 24, 16, 36 }, [M_BRINE] = { 58, 90, 112 }, [M_WINE] = { 104, 20, 70 }, [M_DREAM] = { 118, 76, 168 },
    [M_THIMBLE] = { 96, 180, 150 } };

static uint8_t depth[WH][WW];                   /* cells from the nearest air, up to 7 */
static void measure_depth(int x0, int y0, int x1, int y1)
{
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int d = 0;
            if (is_solid(mat[y][x]))
                for (d = 1; d < 7; d++)
                    if (!is_solid(cell(x - d, y)) || !is_solid(cell(x + d, y)) || !is_solid(cell(x, y - d)) ||
                        !is_solid(cell(x, y + d)) || !is_solid(cell(x - d / 2 - 1, y - d / 2 - 1)) ||
                        !is_solid(cell(x + d / 2 + 1, y + d / 2 + 1)))
                        break;
            depth[y][x] = d;
        }
}

/* a field that is 1 in the middle of a matching cell and 0 in the middle of others, sampled between centres */
static float field(float fx, float fy, bool (*match)(int))
{
    int x = (int)floorf(fx), y = (int)floorf(fy);
    float ax = fx - x, ay = fy - y;
    float a = match(cell(x, y)), b = match(cell(x + 1, y)), c = match(cell(x, y + 1)), d = match(cell(x + 1, y + 1));
    return (a + (b - a) * ax) * (1 - ay) + (c + (d - c) * ax) * ay;
}
static bool m_solid(int m) { return is_solid(m); }
static bool m_wet(int m) { return is_liquid(m) || is_solid(m); }
static float deep_at(float fx, float fy)
{
    int x = (int)floorf(fx), y = (int)floorf(fy);
    float ax = fx - x, ay = fy - y;
#define DP(i, j) (inside(i, j) ? depth[j][i] : 7)
    float a = DP(x, y), b = DP(x + 1, y), c = DP(x, y + 1), d = DP(x + 1, y + 1);
    return (a + (b - a) * ax) * (1 - ay) + (c + (d - c) * ax) * ay;
#undef DP
}

static void paint_cell(int cx, int cy)
{
    int m = mat[cy][cx];
    shown[cy][cx] = m;
    for (int py = CELL_AT(cy); py < CELL_AT(cy + 1); py++)
        for (int px = CELL_AT(cx); px < CELL_AT(cx + 1); px++) {
            int j = py - CELL_AT(cy);
            float fx = (px + .5f) / CELL - .5f, fy = (py + .5f) / CELL - .5f;
            float s = field(fx, fy, m_solid);
            float alpha = clampf((s - .44f) * 3.6f + .5f, 0, 1);
            float r = 0, g = 0, b = 0, a = 0;
            /* liquid and gas lie behind the stone's rounded edge */
            int lm = m;
            if (is_solid(m)) {
                if (is_liquid(cell(cx - 1, cy))) lm = cell(cx - 1, cy);
                else if (is_liquid(cell(cx + 1, cy))) lm = cell(cx + 1, cy);
                else if (is_liquid(cell(cx, cy - 1))) lm = cell(cx, cy - 1);
                else lm = M_EMPTY;
            }
            if (is_liquid(lm) && field(fx, fy, m_wet) > .46f) {
                bool top = !is_liquid(cell(cx, cy - 1)) && !is_solid(cell(cx, cy - 1));
                float wave = sinf(px * .18f + frames * .06f + lm) + sinf(px * .46f - frames * .04f + py * .1f);
                const uint8_t *q = liquid_rgb[lm];
                if (lm == M_LAVA) {
                    float h = .5f + .25f * sinf(px * .22f + frames * .05f) + .25f * sinf(py * .34f - frames * .08f + px * .06f);
                    r = 170 + 85 * h; g = 40 + 170 * h * h; b = 20 + 40 * h * h; a = 1;
                } else {
                    int over_head = 0;
                    while (over_head < 9 && is_liquid(cell(cx, cy - over_head - 1))) over_head++;
                    float deep = over_head + (py - CELL_AT(cy)) / CELL;
                    float lift = 1.12f + .07f * wave - clampf(deep, 0, 9) * .065f;
                    r = q[0] * lift; g = q[1] * lift; b = q[2] * lift; a = .9f;
                    if (top && j < 1 + (wave > .7f)) { r += 80; g += 90; b += 90; a = 1; }
                    if (((px + (int)(wave * 3)) % 13 == 0) && ((py + cy) % 5 == 0)) { r += 50; g += 55; b += 60; }
                }
            } else if (m == M_FIRE) {
                float h = .5f + .5f * sinf(px + frames * .3f) * sinf(py * .8f + frames * .21f);
                r = 255; g = 90 + 150 * h; b = 30 + 60 * h; a = .4f + .6f * h;
            } else if (m == M_SMOKE || m == M_STEAM) {
                float h = .5f + .5f * sinf(px * .38f + frames * .03f) * sinf(py * .46f - frames * .05f);
                int v = m == M_STEAM ? 170 : 90;
                r = v; g = v + 8; b = v + 22; a = .25f + .35f * h;
            } else if (m == M_MOSS) {
                int h = (px * 7 + py * 13) % 11;
                r = 50 + h * 6; g = 120 + h * 9; b = 60 + h * 3; a = h > 2 ? .95f : 0;
            }
            if (alpha > 0) {
                int sm = m;
                if (!is_solid(sm)) {                    /* a rounded edge reaching into the next cell */
                    static const int8_t near[8][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { -1, -1 }, { 1, -1 },
                                                       { -1, 1 }, { 1, 1 } };
                    for (int k = 0; k < 8; k++)
                        if (is_solid(cell(cx + near[k][0], cy + near[k][1]))) { sm = cell(cx + near[k][0], cy + near[k][1]); break; }
                }
                {
                    int mx = (int)floorf((px + 2 * sinf(py * .62f) + sinf(py * 1.66f)) / CELL);
                    int my = (int)floorf((py + 2 * sinf(px * .54f) + sinf(px * 1.42f)) / CELL);
                    if (is_solid(cell(mx, my)) && sm != M_GHOST && sm != M_VEIL) sm = cell(mx, my);
                }
                const Img *t = im_tex[sm == M_DIRT ? 1 : sm == M_BEDROCK ? 2 : sm == M_SAND || sm == M_SALT || sm == M_ASH ? 3
                                      : sm == M_BRICK ? 4 : sm == M_WOOD ? 5 : 0];
                const uint8_t *p = t->px + (((py % t->h) * t->w) + (px % t->w)) * 4;
                float tr = p[0], tg = p[1], tb = p[2];
                if (sm == M_SALT) { float l = (tr + tg + tb) / 3; tr = l * .9f + 70; tg = l * .9f + 76; tb = l * .9f + 82; }
                if (sm == M_ASH) { float l = (tr + tg + tb) / 4; tr = l; tg = l; tb = l + 10; }
                if (sm == M_GOLD) { float l = (tr + tg + tb) / 3; tr = l * 2.6f + 40; tg = l * 2.0f + 20; tb = l * .6f; }
                if (sm == M_GHOST) { tr = tr * .5f + 70; tg = tg * .4f + 30; tb = tb * .6f + 110; }
                if (sm == M_VEIL && has(R_EYE) && ((px / 3 + py / 3) & 7) == 0) { tg += 90; tb += 90; }
                /* the edge of the stone turns toward or away from the light */
                float d = deep_at(fx, fy);
                float gx = deep_at(fx + .6f, fy) - deep_at(fx - .6f, fy), gy = deep_at(fx, fy + .6f) - deep_at(fx, fy - .6f);
                float bevel = clampf(1.6f - d * .55f, 0, 1);
                float lit = 1 + bevel * (gx * .42f + gy * .62f);
                float fade = clampf(1.25f - (d - 1.6f) * .24f, .06f, 1);
                float shade = clampf(lit, .35f, 1.75f) * fade * .9f;
                if (sm == M_GOLD) shade = clampf(lit, .6f, 1.6f);
                tr *= shade; tg *= shade; tb *= shade;
                if (s < .62f) { tr *= .3f; tg *= .3f; tb *= .36f; }                                 /* ink line */
                else if (field(fx, fy - .75f, m_solid) < .45f && sm != M_GHOST) {                     /* a lit lip on top */
                    int lr = 150, lg = 190, lb = 180;
                    if (sm == M_DIRT || sm == M_SAND) { lr = 206; lg = 164; lb = 104; }
                    if (sm == M_WOOD) { lr = 190; lg = 140; lb = 90; }
                    tr = tr * .35f + lr * .65f; tg = tg * .35f + lg * .65f; tb = tb * .35f + lb * .65f;
                }
                if (sm == M_GHOST) alpha *= .72f;
                r = r * a * (1 - alpha) + tr * alpha;
                g = g * a * (1 - alpha) + tg * alpha;
                b = b * a * (1 - alpha) + tb * alpha;
                a = alpha + a * (1 - alpha);
            } else { r *= a; g *= a; b *= a; }
            cave[py][px] = (uint32_t)(clampf(a, 0, 1) * 255) << 24 | (uint32_t)clampf(r, 0, 255) << 16 |
                           (uint32_t)clampf(g, 0, 255) << 8 | (uint32_t)clampf(b, 0, 255);
        }
}

/* repaint what changed in and around the view; liquids and fire also move on their own */
static void sync_cave(int ox, int oy)
{
    static uint8_t dirty[WH][WW];
    if (repaint) { memset(shown, 255, sizeof shown); repaint = 0; }
    int x0 = ox - 6, y0 = oy - 6, x1 = ox + VW + 8, y1 = oy + VH + 8;
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > WW ? WW : x1; y1 = y1 > WH ? WH : y1;
    bool shape = false;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int m = mat[y][x], was = shown[y][x];
            if (was == 255 || m != was) {
                int reach = was == 255 ? 0 : is_solid(m) != is_solid(was) ? 3 : 1;
                if (was == 255 || is_solid(m) != is_solid(was)) shape = true;
                for (int j = -reach; j <= reach; j++)
                    for (int i = -reach; i <= reach; i++)
                        if (inside(x + i, y + j)) dirty[y + j][x + i] = 1;
            } else if ((is_liquid(m) || m == M_FIRE || m == M_SMOKE || m == M_STEAM) && !((x / 8 + y / 8 + frames) % 4))
                dirty[y][x] = 1;
        }
    if (shape) measure_depth(x0 > 2 ? x0 - 2 : 0, y0 > 2 ? y0 - 2 : 0, x1 < WW - 2 ? x1 + 2 : WW, y1 < WH - 2 ? y1 + 2 : WH);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (dirty[y][x]) { paint_cell(x, y); dirty[y][x] = 0; }
}

/* ------------------------------------------------------------------ drawing */
static inline uint32_t over(uint32_t d, int r, int g, int b, int a)
{
    int dr = d >> 16 & 255, dg = d >> 8 & 255, db = d & 255;
    return RGB(dr + (r - dr) * a / 255, dg + (g - dg) * a / 255, db + (b - db) * a / 255);
}
static void dot(int x, int y, int r, int g, int b, int a)
{
    if ((unsigned)x < OUT_W && (unsigned)y < OUT_H) fb[y * OUT_W + x] = over(fb[y * OUT_W + x], r, g, b, a);
}
static void blob(float cx, float cy, float rad, int r, int g, int b, int a)
{
    for (int y = (int)(cy - rad - 1); y <= (int)(cy + rad + 1); y++)
        for (int x = (int)(cx - rad - 1); x <= (int)(cx + rad + 1); x++) {
            float c = clampf(rad - hypotf(x + .5f - cx, y + .5f - cy) + .5f, 0, 1);
            if (c >= .5f) dot(x, y, r, g, b, a);
        }
}

static void glow(float cx, float cy, float rad, int r, int g, int b)
{
    for (int y = (int)(cy - rad); y <= (int)(cy + rad); y++)
        for (int x = (int)(cx - rad); x <= (int)(cx + rad); x++) {
            if ((unsigned)x >= OUT_W || (unsigned)y >= OUT_H) continue;
            float k = 1 - ((x - cx) * (x - cx) + (y - cy) * (y - cy)) / (rad * rad);
            if (k <= 0) continue;
            k *= k;
            uint32_t d = fb[y * OUT_W + x];
            int nr = (d >> 16 & 255) + (int)(r * k), ng = (d >> 8 & 255) + (int)(g * k), nb = (d & 255) + (int)(b * k);
            fb[y * OUT_W + x] = RGB(nr > 255 ? 255 : nr, ng > 255 ? 255 : ng, nb > 255 ? 255 : nb);
        }
}

/* ------------------------------------------------------------------ light */
#define GW (OUT_W / 8 + 2)
#define GH (OUT_H / 8 + 2)
static int light_grid[GH][GW][3];                /* 256 = as painted */
static struct { float x, y, rad, r, g, b; } lamps[24];
static int nlamp;
static void lamp(float x, float y, float rad, float r, float g, float b)
{
    if (nlamp < 24) { lamps[nlamp].x = x; lamps[nlamp].y = y; lamps[nlamp].rad = rad;
                      lamps[nlamp].r = r; lamps[nlamp].g = g; lamps[nlamp].b = b; nlamp++; }
}
static void build_light(float lx, float ly)
{
    float rad = game_light() * 1.3f;
    bool dark = rooms[S.room].dark && state != ST_TITLE;
    for (int j = 0; j < GH; j++)
        for (int i = 0; i < GW; i++) {
            float x = i * 8, y = j * 8;
            float r = dark ? .26f : .55f, g = dark ? .22f : .50f, b = dark ? .42f : .76f;
            float q = hypotf(x - lx, y - ly) / rad;
            if (q < 1.35f) {
                float k = clampf((1.35f - q) / .75f, 0, 1);
                k = k * k * (3 - 2 * k);
                r += .78f * k; g += .62f * k; b += .36f * k;
            }
            for (int n = 0; n < nlamp; n++) {
                float d = hypotf(x - lamps[n].x, y - lamps[n].y) / lamps[n].rad;
                if (d < 1) { float k = (1 - d) * (1 - d); r += lamps[n].r * k; g += lamps[n].g * k; b += lamps[n].b * k; }
            }
            light_grid[j][i][0] = (int)(clampf(r, 0, 1.6f) * 256);
            light_grid[j][i][1] = (int)(clampf(g, 0, 1.5f) * 256);
            light_grid[j][i][2] = (int)(clampf(b, 0, 1.5f) * 256);
        }
}
static void light_at(int x, int y, int *l)
{
    int i = x < 0 ? 0 : x >= OUT_W ? GW - 2 : x / 8, j = y < 0 ? 0 : y >= OUT_H ? GH - 2 : y / 8;
    for (int k = 0; k < 3; k++) l[k] = light_grid[j][i][k];
}

/* a figure from the studio: anchored, maybe mirrored, hung upside down, shrunk, tinted or faint */
static void figure(const Img *s, int frame, float x, float y, bool flip, bool up, float scale, const uint8_t *tint, int alpha)
{
    int w = (int)(s->w * scale + .5f), h = (int)(s->h * scale + .5f);
    int left = (int)(x - (flip ? s->w - s->ox : s->ox) * scale + .5f);
    int top = up ? (int)(y - (s->h - s->oy) * scale) - (int)(18 * scale) : (int)(y - s->oy * scale + .5f);
    if (left >= OUT_W || top >= OUT_H || left + w <= 0 || top + h <= 0) return;
    int l[3];
    light_at(left + w / 2, top + h / 2, l);
    for (int k = 0; k < 3; k++) l[k] = l[k] < 180 ? 180 : l[k] > 290 ? 290 : l[k];   /* figures stay readable */
    const uint8_t *base = s->px + (size_t)(frame % s->frames) * s->w * s->h * 4;
    for (int j = 0; j < h; j++) {
        if ((unsigned)(top + j) >= OUT_H) continue;
        int v = (int)(j / scale);
        if (v >= s->h) v = s->h - 1;
        if (up) v = s->h - 1 - v;
        uint32_t *out = &fb[(top + j) * OUT_W];
        for (int i = 0; i < w; i++) {
            if ((unsigned)(left + i) >= OUT_W) continue;
            int u = (int)(i / scale);
            if (u >= s->w) u = s->w - 1;
            const uint8_t *p = base + (v * s->w + (flip ? s->w - 1 - u : u)) * 4;
            if (!p[3]) continue;
            int r = p[0], g = p[1], b = p[2];
            if (tint) { int k = (r + g + b) / 3; r = tint[0] * (k + 60) / 255; g = tint[1] * (k + 60) / 255; b = tint[2] * (k + 60) / 255; }
            r = r * l[0] >> 8; g = g * l[1] >> 8; b = b * l[2] >> 8;
            out[left + i] = over(out[left + i], r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b, p[3] * alpha / 255);
        }
    }
}

/* ------------------------------------------------------------------ words */
#define LINE 11
static const char *named(int m) { return m >= 0 && m < M_COUNT && material_name[m] ? material_name[m] : "Something"; }
static int text_width(const char *s)
{
    int w = 0;
    for (; *s; s++) w += font_pixel.glyphs[*s >= 32 && *s < 127 ? *s - 32 : '?' - 32].adv;
    return w ? w - 1 : 0;
}
static void put_text(int x, int y, const char *s, uint32_t c)
{
    for (; *s; s++) {
        const Glyph *g = &font_pixel.glyphs[*s >= 32 && *s < 127 ? *s - 32 : '?' - 32];
        const uint8_t *p = font_pixel.pix + g->off;
        for (int j = 0; j < font_pixel.h; j++)
            for (int i = 0; i < g->w; i++)
                if (p[j * g->w + i]) dot(x + i, y + j, c >> 16 & 255, c >> 8 & 255, c & 255, 255);
        x += g->adv;
    }
}
/* every word in the game: one hand, one ink edge, one shadow */
static void words(int x, int y, const char *s, uint32_t c)
{
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++)
            if (i || j) put_text(x + i, y + j, s, RGB(9, 7, 18));
    put_text(x + 1, y + 2, s, RGB(9, 7, 18));
    put_text(x, y, s, c);
}
static void centred(int y, const char *s, uint32_t c) { words(OUT_W / 2 - text_width(s) / 2, y, s, c); }

#define TXT RGB(240, 232, 208)
#define TXT_DIM RGB(140, 134, 172)
#define TXT_TEAL RGB(160, 230, 230)
#define TXT_GOLD RGB(255, 210, 100)

static void fill_rect(int x, int y, int w, int h, uint32_t c, int alpha)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) dot(x + i, y + j, c >> 16 & 255, c >> 8 & 255, c & 255, alpha);
}
static void gem(int x, int y, uint32_t c)
{
    for (int j = -3; j <= 3; j++)
        for (int i = -3; i <= 3; i++) {
            int d = abs(i) + abs(j);
            if (d == 3) dot(x + i, y + j, 9, 7, 18, 255);
            else if (d < 3) {
                int lift = i + j < 0 ? 60 : i + j > 0 ? -40 : 0;
                int r = (c >> 16 & 255) + lift, g = (c >> 8 & 255) + lift, b = (c & 255) + lift;
                dot(x + i, y + j, r < 0 ? 0 : r > 255 ? 255 : r, g < 0 ? 0 : g > 255 ? 255 : g, b < 0 ? 0 : b > 255 ? 255 : b, 255);
            }
        }
}
/* the one frame everything sits in: ink, a bevel of pale stone, a dark field, four crimson studs */
static void frame(int x, int y, int w, int h, int alpha, bool studs)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int e = i < j ? i : j;
            if (w - 1 - i < e) e = w - 1 - i;
            if (h - 1 - j < e) e = h - 1 - j;
            if ((i < 2 || i >= w - 2) && (j < 2 || j >= h - 2) && (i == 0 || i == w - 1) + (j == 0 || j == h - 1) == 2) continue;
            bool light = j == e || i == e;                    /* top and left catch the light */
            if (e == 0) dot(x + i, y + j, 9, 7, 18, 255);
            else if (e == 1) dot(x + i, y + j, light ? 156 : 82, light ? 146 : 70, light ? 190 : 116, 255);
            else if (e == 2) dot(x + i, y + j, light ? 30 : 56, light ? 24 : 48, light ? 48 : 82, 255);
            else {
                int v = 30 - j * 18 / h;
                dot(x + i, y + j, v / 2 + 3, v / 2, v + 8, alpha);
            }
        }
    if (studs) {
        gem(x + 2, y + 2, RGB(196, 40, 88));
        gem(x + w - 3, y + 2, RGB(196, 40, 88));
        gem(x + 2, y + h - 3, RGB(196, 40, 88));
        gem(x + w - 3, y + h - 3, RGB(196, 40, 88));
    }
}
static void meter(int x, int y, int w, int h, int fill, uint32_t c)
{
    fill_rect(x - 1, y - 1, w + 2, h + 2, RGB(9, 7, 18), 255);
    fill_rect(x, y, w, h, RGB(38, 34, 62), 255);
    if (fill > w) fill = w;
    if (fill <= 0) return;
    int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    fill_rect(x, y, fill, h, c, 255);
    fill_rect(x, y, fill, 1, RGB(r + (255 - r) / 2, g + (255 - g) / 2, b + (255 - b) / 2), 255);
    fill_rect(x, y + h - 1, fill, 1, RGB(r * 3 / 5, g * 3 / 5, b * 3 / 5), 255);
}
/* a pad button, drawn: round, lettered, with its word beside it. Returns the width used. */
static int button(int x, int y, const char *key, const char *what, bool draw)
{
    int k = text_width(key), w = k < 5 ? 11 : k + 6;
    if (draw) {
        for (int j = 0; j < 11; j++)
            for (int i = 0; i < w; i++) {
                if ((i < 3 || i >= w - 3) && (j < 3 || j >= 8) &&
                    (i < 3 ? 3 - i : i - (w - 4)) + (j < 3 ? 3 - j : j - 7) > 3) continue;
                dot(x + i, y - 2 + j, j < 5 ? 236 : 190, j < 5 ? 228 : 176, j < 5 ? 196 : 150, 255);
            }
        put_text(x + (w - k + 1) / 2, y, key, RGB(30, 20, 46));
        if (what) words(x + w + 4, y, what, TXT);
    }
    return w + (what ? 4 + text_width(what) : 0);
}
static int wrap(const char *s, int y, int width, bool draw, uint32_t c)
{
    int lines = 0;
    while (*s && lines < 10) {
        char line[96];
        int n = 0, cut = 0;
        while (s[n] && n < (int)sizeof line - 1) {
            line[n] = s[n];
            line[n + 1] = 0;
            if (text_width(line) > width) break;
            n++;
            if (s[n] == ' ' || !s[n]) cut = n;
        }
        if (!cut) cut = n ? n : 1;
        memcpy(line, s, cut);
        line[cut] = 0;
        if (draw) centred(y + lines * LINE, line, c);
        lines++;
        s += cut;
        while (*s == ' ') s++;
    }
    return lines;
}
static void wrap_in(const char *s, int cx, int y, int width, uint32_t c)
{
    const char *cut = text_width(s) > width ? strchr(s, ' ') : NULL;
    if (!cut) { words(cx - text_width(s) / 2, y + 4, s, c); return; }
    char first[48];
    snprintf(first, sizeof first, "%.*s", (int)(cut - s), s);
    words(cx - text_width(first) / 2, y, first, c);
    words(cx - text_width(cut + 1) / 2, y + LINE - 1, cut + 1, c);
}
/* carved lettering from the studio, untouched by the cave's light */
static void logo(const Img *m, int cx, int top)
{
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++) {
            const uint8_t *p = m->px + (y * m->w + x) * 4;
            if (p[3]) dot(cx - m->ox + x, top - m->oy + y + 3, p[0], p[1], p[2], p[3]);
        }
}
/* words spoken or read, kept out of the way of whoever is standing there */
static void speech_at(const char *s, int y)
{
    int n = wrap(s, 0, 272, false, 0), h = n * LINE + 16;
    frame(12, y, OUT_W - 24, h, 232, true);
    wrap(s, y + 9, 272, true, TXT);
}
static void speech(const char *s, bool top)
{
    speech_at(s, top ? 36 : OUT_H - 22 - wrap(s, 0, 272, false, 0) * LINE);
}
static uint32_t stuff(int m)
{
    if (is_liquid(m) && m != M_LAVA) return RGB(liquid_rgb[m][0], liquid_rgb[m][1], liquid_rgb[m][2]);
    return m == M_SAND ? RGB(196, 160, 100) : m == M_SALT ? RGB(230, 232, 236) : m == M_ASH ? RGB(120, 122, 134)
         : m == M_LAVA ? RGB(250, 130, 40) : RGB(180, 180, 180);
}
/* a soft patch of shade where something stands */
static void shadow(float cx, float cy, int rx)
{
    for (int j = -2; j <= 2; j++)
        for (int i = -rx; i <= rx; i++) {
            float q = 1 - (float)(i * i) / (rx * rx) - (float)(j * j) / 6.f;
            if (q > 0) dot((int)cx + i, (int)cy + j, 6, 4, 16, (int)(150 * (q > .5f ? 1 : q * 2)));
        }
}

/* ------------------------------------------------------------------ the things in the chamber */
static void items_draw(float ox, float oy)
{
    for (int i = 0; i < NITEM; i++) {
        const Item *it = &items[i];
        if (!it->on) continue;
        float x = it->x * CELL - ox + 1, y = it->y * CELL - oy + 2;
        if (x < -50 || x > OUT_W + 50 || y < -15 || y > OUT_H + 75) continue;
        int slow = (frames >> 5) & 1;
        float bob = sinf((frames + i * 37) * .05f) * 2;
        switch (it->type) {
        case T_LANTERN: figure(im_lantern, S.lit >> S.room & 1 ? 1 + ((frames >> 4) & 1) : 0, x, y, false, false, 1, 0, 255); break;
        case T_SIGN: figure(im_grave, 0, x, y, false, false, 1, 0, 255); break;
        case T_RELIC: figure(im_relic, it->arg, x, y - 4 - bob, false, false, 1, 0, 255); break;
        case T_FLASK: figure(im_flask, 0, x, y - 4 - bob, false, false, 1, 0, 255); break;
        case T_PAGE: figure(im_page, slow, x, y - 4 - bob, false, false, 1, 0, 255); break;
        case T_FLAME: figure(im_ember, slow, x, y - 2 - bob, false, false, 1, 0, 255); break;
        case T_BELL: figure(im_bell, 0, x + (it->t ? ((it->t >> 1) & 1) * 2 - 1 : 0), y, false, false, 1, 0, 255); break;
        case T_LEVER: if (!it->done) figure(im_lock, 0, x, y - 2, false, false, 1, 0, 255); break;
        case T_BASIN:
            if (it->th->arg == 1) {
                for (int k = 0; k < NFLAME; k++) {                 /* seven sconces in an arch */
                    float sx = x - 66 + k * 22, sy = y - 44 - (k > 0 && k < 6 ? 10 : 0) - (k > 1 && k < 5 ? 7 : 0);
                    bool full = state == ST_END || k < S.flames;
                    figure(im_sconce, full ? 1 + (((frames >> 3) + k) & 1) : 0, sx, sy, false, false, 1, 0, 255);
                    if (full) glow(sx, sy - 9, 16, 110, 60, 12);
                }
            } else figure(im_font, slow, x, y, false, false, 1, 0, 255);
            break;
        case T_NPC: {
            int a = (frames >> 5) & 1, flip = P.x >> 8 < it->x;
            static const uint8_t violet[3] = { 150, 100, 220 };
            if (it->arg != N_MOTH && it->arg != N_GHOST && it->arg != N_MIRROR && (it->arg != N_SNUFFER || it->th->need))
                shadow(x, y, it->arg == N_GIANT || it->arg == N_SNUFFER ? 28 : 11);
            switch (it->arg) {
            case N_SEXTON: figure(im_sexton, (frames >> 4) % 13 == 0, x, y, flip, false, 1, 0, 255); break;
            case N_MOTH: figure(im_moth, (frames >> 3) & 1, x, y - bob, flip, false, 1, 0, 255); break;
            case N_CLERK: figure(im_clerk, a, x, y, flip, false, 1, 0, 255); break;
            case N_FROG: figure(im_frog, a ^ (i & 1), x, y, flip, false, 1, 0, 255); break;
            case N_GIANT:
                figure(im_giant, (frames >> 6) & 1, x, y, false, false, 1, 0, 255);
                if (!it->done) words(x + 22, y - 55 - ((frames >> 3) & 15), "z", RGB(200, 190, 170));
                break;
            case N_CLOCK: figure(im_clock, a, x, y, false, false, 1, 0, 255); break;
            case N_MIRROR: figure(im_wick, (frames >> 5) & 1, x, y, P.face > 0, false, 1, violet, 220); break;
            case N_GHOST:
                if (drunk(M_BLOOD) || it->done || (frames & 15) < 3)
                    figure(im_ghost, a, x, y - bob * 2, flip, false, 1, 0, it->done ? 255 : 200);
                break;
            case N_SPORE: figure(im_spore, a, x, y, false, false, 1, 0, 255); break;
            case N_SNUFFER:
                if (!it->th->need) break;
                figure(it->done ? im_asleep : im_snuffer, (frames >> (it->done ? 6 : 4)) & 1, x, y, flip, false, 1, 0, 255);
                break;
            case N_STARS: figure(im_stars, a, x, y, false, false, 1, 0, 255); break;
            }
            break;
        }
        default: break;
        }
    }
}

/* ------------------------------------------------------------------ things that are not there */
#define TRAIL 256
static struct { float x, y; int face; } trail[TRAIL];
static void dreams(float ox, float oy, float lx, float ly)
{
    static int room = -1, n;
    if (room != S.room) { room = S.room; n = 0; }
    trail[n % TRAIL].x = P.x * (float)CELL / 256;
    trail[n % TRAIL].y = P.y * (float)CELL / 256;
    trail[n % TRAIL].face = P.face;
    n++;
    /* you, a few seconds ago */
    if (n >= TRAIL && (frames / 600) % 3 == 1) {
        float x = trail[n % TRAIL].x - ox, y = trail[n % TRAIL].y - oy + 2;
        static const uint8_t violet[3] = { 140, 110, 230 };
        if (hypotf(x - lx, y - 12 - ly) > 37)
            figure(im_wick, (frames >> 5) & 1, x, y, trail[n % TRAIL].face < 0, false, 1, violet,
                   90 + (int)(40 * sinf(frames * .13f)));
    }
    /* eyes in the dark */
    int beat = frames / 420, t = frames % 420;
    if (t > 150 && t < 300 && t % 97 >= 6) {
        unsigned seed = (beat * 7 + S.room) * 2246822519u;
        int x = (seed >> 7) % (OUT_W - 26) + 12, y = (seed >> 17) % (OUT_H - 74) + 37;
        int cx = (int)((x + ox) / CELL), cy = (int)((y + oy) / CELL);
        if (inside(cx, cy) && mat[cy][cx] == M_EMPTY && hypotf(x - lx, y - ly) > 110) {
            int fade = t < 170 ? (t - 150) * 12 : t > 280 ? (300 - t) * 12 : 240;
            static const char *const eye[3] = { ".###.", "##o##", ".###." };
            for (int e = 0; e < 2; e++) {
                glow(x + e * 8 + 2, y + 1, 7, (seed & 1 ? 40 : 60) * fade / 240, 30 * fade / 240, 60 * fade / 240);
                for (int j = 0; j < 3; j++)
                    for (int i = 0; i < 5; i++) {
                        if (eye[j][i] == '#') dot(x + e * 8 + i, y + j, seed & 1 ? 226 : 255, seed & 1 ? 236 : 206, seed & 1 ? 255 : 96, fade);
                        else if (eye[j][i] == 'o') dot(x + e * 8 + i, y + j, 30, 10, 40, fade);
                    }
            }
        }
    }
}

/* the air of each depth: motes, bubbles, amber dust, bone ash, sparks */
static void air(int region)
{
    static const uint8_t col[6][2][3] = {
        { { 190, 160, 240 }, { 140, 230, 240 } }, { { 130, 220, 230 }, { 200, 250, 255 } }, { { 255, 200, 90 }, { 255, 230, 150 } },
        { { 200, 150, 255 }, { 250, 220, 255 } }, { { 214, 208, 190 }, { 170, 170, 180 } }, { { 255, 130, 40 }, { 255, 210, 90 } } };
    static const float rise[6] = { .14f, .28f, -.08f, .1f, -.12f, .55f };
    for (int i = 0; i < 34; i++) {
        unsigned seed = i * 2654435761u;
        float speed = fabsf(rise[region]) * (.5f + ((seed >> 8) % 100) / 100.f);
        float t = fmodf(frames * speed + (seed >> 16) % OUT_H, OUT_H);
        float y = rise[region] > 0 ? OUT_H - t : t;
        int x = (int)fmodf(seed % OUT_W + 7 * sinf(frames * .011f + i) + OUT_W, OUT_W), yy = (int)y;
        const uint8_t *c = col[region][(seed >> 24) % 3 == 0];
        int a = 90 + (int)(80 * sinf(frames * .04f + i * 1.7f));
        if (region == 1 && (seed >> 27 & 3) == 0) {                  /* a bubble */
            dot(x, yy - 1, c[0], c[1], c[2], a); dot(x, yy + 1, c[0], c[1], c[2], a / 2);
            dot(x - 1, yy, c[0], c[1], c[2], a); dot(x + 1, yy, c[0], c[1], c[2], a / 2);
        } else {
            dot(x, yy, c[0], c[1], c[2], a + 60);
            if ((seed >> 28) % 4 == 0) { dot(x + 1, yy, c[0], c[1], c[2], a / 2); dot(x, yy + 1, c[0], c[1], c[2], a / 2); }
        }
    }
}

/* dust underfoot when Wick jumps or lands */
static struct { float x, y, vx, vy; int t; } dust[40];
static void kick_dust(float x, float y, int n, float power)
{
    static int next;
    for (int i = 0; i < n; i++) {
        next = (next + 1) % 40;
        float side = i & 1 ? 1 : -1;
        dust[next].x = x + side * rndn(5); dust[next].y = y - 1;
        dust[next].vx = side * (rndn(100) / 130.f) * power; dust[next].vy = -(rndn(100) / 260.f) * power;
        dust[next].t = 14 + rndn(10);
    }
}
static void draw_dust(float ox, float oy)
{
    for (int i = 0; i < 40; i++) {
        if (!dust[i].t) continue;
        dust[i].t--;
        dust[i].x += dust[i].vx; dust[i].y += dust[i].vy;
        dust[i].vx *= .9f; dust[i].vy *= .92f;
        int x = (int)(dust[i].x - ox), y = (int)(dust[i].y - oy), a = dust[i].t * 10;
        if (a > 200) a = 200;
        dot(x, y, 190, 176, 196, a);
        if (dust[i].t > 9) { dot(x + 1, y, 160, 146, 176, a); dot(x, y - 1, 210, 200, 216, a); }
    }
}

/* ------------------------------------------------------------------ the far wall, what hangs before it, the cave */
static void scene(float ox, float oy, int region, bool with_cave)
{
    static const uint8_t tint[6][3] = { { 132, 160, 232 }, { 96, 186, 206 }, { 232, 170, 100 }, { 176, 130, 232 },
                                        { 176, 176, 168 }, { 240, 112, 92 } };
    const uint8_t *tn = tint[region];
    int vary = 236 + (rooms[S.room].sky % 3) * 14;
    int slow = frames % 1536 < 768 ? frames % 768 : 767 - frames % 768;          /* the colour breathes */
    int br = tn[0] * vary / 256 * (14 * 768 + slow * 3) / (16 * 768), bg = tn[1] * vary / 256 * (16 * 768 - slow * 2) / (16 * 768),
        bb = tn[2] * vary / 256 * (15 * 768 + slow) / (16 * 768);
    const Img *far = im_far[region], *mid = im_mid[region];
    static int column[OUT_W], column2[OUT_W];
    int iox = (int)ox, ioy = (int)oy;
    for (int y = 0; y < OUT_H; y++) {
        float sway = 2 * sinf(y * .045f + frames * .017f) + sinf(y * .022f - frames * .011f);
        int sx = (int)(ox * .35f + sway) + far->w * 4, sy = ((int)(oy * .35f) + y) % far->h;
        int sx2 = (int)(ox * .7f + sway * .4f) + mid->w * 4, sy2 = ((int)(oy * .7f) + y + (int)(1.5f * sinf(frames * .02f))) % mid->h;
        const uint8_t *row = far->px + sy * far->w * 4, *row2 = mid->px + (sy2 < 0 ? sy2 + mid->h : sy2) * mid->w * 4;
        for (int x = 0; x < OUT_W; x++) { column[x] = (sx + x) % far->w * 4; column2[x] = (sx2 + x) % mid->w * 4; }
        const uint32_t *cv = with_cave ? &cave[ioy + y][iox] : NULL;
        uint32_t *out = &fb[y * OUT_W];
        const int (*g0)[3] = (const int (*)[3])light_grid[y / 8], (*g1)[3] = (const int (*)[3])light_grid[y / 8 + 1];
        int fy = y & 7;
        for (int x = 0; x < OUT_W; x += 8) {
            int i = x / 8, l[3], d[3];
            for (int k = 0; k < 3; k++) {
                int a = g0[i][k] * (8 - fy) + g1[i][k] * fy, b = g0[i + 1][k] * (8 - fy) + g1[i + 1][k] * fy;
                l[k] = a; d[k] = (b - a) / 8;                   /* 8 times too big */
            }
            for (int n = x; n < x + 8; n++) {
                uint32_t c = cv ? cv[n] : 0;
                int a = c >> 24, r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
                if (a < 255) {
                    const uint8_t *p = row + column[n], *q = row2 + column2[n];
                    int inv = 255 - a, pr, pg, pb;
                    if (q[3]) { pr = q[0] * br >> 9; pg = q[1] * bg >> 9; pb = q[2] * bb >> 9; }
                    else { pr = p[0] * br >> 8; pg = p[1] * bg >> 8; pb = p[2] * bb >> 8; }
                    if (region == 5 && !q[3] && p[0] > 140 && p[0] > p[2] * 2) { pr = p[0] * 3 / 4; pg = p[1] / 2; pb = p[2] / 3; }
                    r += pr * inv >> 8;
                    g += pg * inv >> 8;
                    b += pb * inv >> 8;
                }
                /* a little violet water over everything, then the lantern */
                r = (r * (l[0] >> 3) >> 8) + 4; g = (g * (l[1] >> 3) >> 8) + 2; b = (b * (l[2] >> 3) >> 8) + 10;
                out[n] = RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
                for (int k = 0; k < 3; k++) l[k] += d[k];
            }
        }
    }
}

/* ------------------------------------------------------------------ the book */
static const char *const tab_name[4] = { "Flasks", "Map", "Alchemy", "Wonders" };
static void draw_book(int lift)
{
    char buf[96];
    int top = lift;
    frame(6, 6 + top, OUT_W - 12, OUT_H - 12, 248, true);
    for (int i = 0; i < 4; i++) {
        int x = 16 + i * 73, w = 69;
        if (i == tab) frame(x, 12 + top, w, 17, 255, false);
        words(x + w / 2 - text_width(tab_name[i]) / 2, 17 + top, tab_name[i], i == tab ? TXT : TXT_DIM);
    }
    fill_rect(14, 32 + top, OUT_W - 28, 1, RGB(100, 86, 140), 255);
    fill_rect(14, 33 + top, OUT_W - 28, 1, RGB(9, 7, 18), 255);
    button(12, 219 + top, "L1", NULL, true);
    button(OUT_W - 12 - button(0, 0, "R1", NULL, false), 219 + top, "R1", NULL, true);
    int cur = book.cursor[tab], bob = (frames >> 4) & 1;
    if (tab == TAB_FLASKS) {
        for (int i = 0; i < NFLASK; i++) {
            int x = 24 + i * 69, y = 40 + top;
            bool have = i < S.nflask;
            frame(x, y, 62, 92, 255, false);
            if (cur == i) gem(x + 31, y - 2 - bob, RGB(255, 190, 70));
            if (!have) { words(x + 31 - text_width("-") / 2, y + 40, "-", TXT_DIM); continue; }
            const Flask *f = &S.flask[i];
            if (f->n) {
                uint32_t c = stuff(f->mat);
                int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255, h = 3 + f->n * 21 / FLASK_FULL;
                for (int j = 0; j < h; j++)
                    for (int k = -9; k <= 9; k++)
                        if (k * k / 100.f + (j - 12) * (j - 12) / 170.f < 1) {
                            int l = j == h - 1 ? 70 : k < -5 ? 30 : k > 5 ? -30 : 0;
                            dot(x + 31 + k, y + 51 - j, r + l < 0 ? 0 : r + l > 255 ? 255 : r + l,
                                g + l < 0 ? 0 : g + l > 255 ? 255 : g + l, b + l < 0 ? 0 : b + l > 255 ? 255 : b + l, 255);
                        }
            }
            figure(im_flask, 0, x + 31, y + 56, false, false, 2, 0, 255);
            const char *name = f->n ? named(f->mat) : "Empty";
            wrap_in(name, x + 31, y + 61, 56, i == pick ? TXT_TEAL : TXT);
            if (i == S.cur) words(x + 31 - text_width("in hand") / 2, y + 80, "in hand", TXT_GOLD);
        }
        words(20, 140 + top, "Relics", TXT_DIM);
        for (int i = 0; i < R_COUNT; i++) {
            int x = 76 + i * 40;
            frame(x - 15, 134 + top, 30, 30, 255, false);
            if (cur == 4 + i) gem(x, 132 + top - bob, RGB(255, 190, 70));
            if (has(i)) figure(im_relic, i, x, 158 + top, false, false, 1, 0, 255);
            else words(x - 2, 145 + top, "?", RGB(80, 74, 116));
        }
        int on = cur - 4;
        if (on >= 0 && has(on)) centred(170 + top, relic_name[on], TXT_GOLD);
        const char *line = story ? story : pick >= 0 && pick < NFLASK ? "Choose a second flask to pour them together."
                         : "Choose two flasks in turn to mix them.";
        wrap(line, 184 + top, 284, true, TXT);
        button(OUT_W / 2 - button(0, 0, "A", "choose", false) / 2, 219 + top, "A", "choose", true);
    } else if (tab == TAB_MAP) {
        for (int i = 0; i < NROOM; i++) {
            int x = 32 + (i % MAPW) * 52, y = 41 + (i / MAPW) * 25 + top;
            bool seen = S.visited >> i & 1;
            if (cur == i) fill_rect(x - 2, y - 2, 48, 21, RGB(255, 196, 80), 150 + 60 * bob);
            if (!seen) { fill_rect(x + 21, y + 8, 2, 2, RGB(90, 84, 130), 255); continue; }
            const Room *r = &rooms[i];
            uint32_t face = r->dark ? RGB(40, 34, 66) : RGB(76, 80, 122), way = RGB(116, 108, 156);
            if (r->exits & EX_L) fill_rect(x - 4, y + 7, 4, 3, way, 255);
            if (r->exits & EX_R) fill_rect(x + 44, y + 7, 4, 3, way, 255);
            if (r->exits & EX_U) fill_rect(x + 20, y - 3, 4, 3, way, 255);
            if (r->exits & EX_D) fill_rect(x + 20, y + 17, 4, 3, way, 255);
            frame(x, y, 44, 17, 0, false);
            fill_rect(x + 3, y + 3, 38, 11, face, 255);
            fill_rect(x + 3, y + 3, 38, 1, RGB(150, 150, 196), 110);
            if (S.lit >> i & 1) { glow(x + 11, y + 8, 9, 120, 70, 10); gem(x + 11, y + 8, RGB(255, 170, 60)); }
            if (i == S.room) {                                  /* a little Wick: flame, wax and cloak */
                fill_rect(x + 28, y + 4, 2, 2, RGB(255, 190, 70), 255);
                fill_rect(x + 27, y + 7, 4, 4, RGB(236, 228, 196), 255);
                fill_rect(x + 26, y + 11, 6, 3, RGB(228, 60, 108), 255);
            }
        }
        const char *name = S.visited >> cur & 1 ? rooms[cur].name : "Somewhere you have not been";
        centred(194 + top, name, TXT);
        centred(207 + top, "Stand by a lantern, then choose a lit one.", TXT_DIM);
        button(OUT_W / 2 - button(0, 0, "A", "travel", false) / 2, 219 + top, "A", "travel", true);
    } else if (tab == TAB_BOOK) {
        for (int i = 0; i < NRECIPE; i++) {
            const Recipe *r = &recipes[i];
            int y = 39 + i * 21 + top;
            bool known = S.known_recipes >> i & 1;
            frame(20, y, OUT_W - 40, 19, 255, false);
            if (known) {
                snprintf(buf, sizeof buf, "%s + %s = %s", named(r->a), named(r->b), named(r->out));
                centred(y + 6, buf, TXT);
                gem(32, y + 9, stuff(r->a));
                gem(OUT_W - 33, y + 9, stuff(r->out));
            } else centred(y + 6, "? + ? = ?", RGB(92, 86, 130));
        }
        centred(211 + top, "Pour and see.", TXT_DIM);
    } else {
        int total = 0;
        for (int i = 0; i < NWONDER; i++) total += found_wonder(i);
        snprintf(buf, sizeof buf, "%d of %d wonders", wonder_count(), NWONDER);
        centred(40 + top, buf, TXT_GOLD);
        meter(90, 52 + top, 140, 3, wonder_count() * 140 / NWONDER, RGB(255, 190, 70));
        int skip = pick < 0 ? 0 : pick, row = 0;
        for (int i = 0; i < NWONDER && row < 11; i++) {
            if (!found_wonder(i)) continue;
            if (skip) { skip--; continue; }
            gem(28, 66 + row * 13 + 3 + top, RGB(80, 190, 200));
            words(38, 66 + row * 13 + top, wonder_name[i], TXT);
            row++;
        }
        if (!row) centred(120 + top, "Nothing yet. Be curious.", TXT_DIM);
        if (total > 8) button(OUT_W / 2 - button(0, 0, "A", "turn the page", false) / 2, 219 + top, "A", "turn the page", true);
    }
}

/* ------------------------------------------------------------------ the title: its own picture */
static void title(void)
{
    for (int y = 0; y < OUT_H; y++)                              /* night closing in from the foot and the sides */
        for (int x = 0; x < OUT_W; x++) {
            int edge = abs(x - OUT_W / 2) - 70, low = y - 110;
            int a = (edge > 0 ? edge : 0) + (low > 0 ? low : 0);
            if (a > 0) fb[y * OUT_W + x] = over(fb[y * OUT_W + x], 7, 4, 20, a > 190 ? 190 : a);
        }
    float bob = 2 * sinf(frames * .022f);
    glow(OUT_W / 2, 50 + bob, 100, 26, 14, 46);
    figure(im_spire, 0, OUT_W / 2, bob - 2, false, false, 1, 0, 255);
    for (int i = 0; i < 10; i++) {                               /* the windows still burn, faintly */
        static const short at[10][2] = { { -33, 10 }, { -11, 10 }, { 11, 10 }, { 33, 10 }, { -22, 35 }, { 0, 35 }, { 22, 35 },
                                         { -11, 59 }, { 11, 59 }, { 0, 84 } };
        glow(OUT_W / 2 + at[i][0], at[i][1] + bob + 5, 9, 46 + (int)(14 * sinf(frames * .09f + i * 2.1f)), 24, 4);
    }
    air(0);
    logo(im_the, OUT_W / 2, 123);
    logo(im_word, OUT_W / 2, 143);
    if ((frames >> 5) % 3 != 2) {
        int w = button(0, 0, "Start", "to descend", false);
        button(OUT_W / 2 - w / 2, 209, "Start", "to descend", true);
    }
    char buf[64];
    snprintf(buf, sizeof buf, "Spire %u  -  L1+R1+Start raises another", (unsigned)S.seed);
    centred(227, buf, TXT_DIM);
}

/* the last touch: fifteen-bit colour with a light ordered dither, as a 16-bit console would show it */
static void console_colour(void)
{
    static const uint8_t bayer[4][4] = { { 0, 2, 0, 2 }, { 3, 1, 3, 1 }, { 0, 2, 0, 2 }, { 3, 1, 3, 1 } };
    for (int y = 0; y < OUT_H; y++)
        for (int x = 0; x < OUT_W; x++) {
            uint32_t c = fb[y * OUT_W + x];
            int d = bayer[y & 3][x & 3] + 2, v[3] = { c >> 16 & 255, c >> 8 & 255, c & 255 };
            for (int k = 0; k < 3; k++) {
                int q = v[k] + d > 255 ? 31 : (v[k] + d) >> 3;
                v[k] = q << 3 | q >> 2;
            }
            fb[y * OUT_W + x] = RGB(v[0], v[1], v[2]);
        }
}
static void darken(int amount)                                   /* 0..256 */
{
    if (amount <= 0) return;
    int keep = 256 - (amount > 256 ? 256 : amount);
    for (int i = 0; i < OUT_W * OUT_H; i++) {
        uint32_t c = fb[i];
        fb[i] = RGB((c >> 16 & 255) * keep >> 8, (c >> 8 & 255) * keep >> 8, ((c & 255) * keep >> 8));
    }
}

static void hud(void)
{
    char buf[32];
    const Flask *f = &S.flask[S.cur];
    const char *name = f->n ? named(f->mat) : "Empty";
    int w = text_width(name) + 34;
    if (w < 92) w = 92;
    frame(4, 4, w, 28, 215, false);
    figure(im_flask, 0, 17, 28, false, false, 1, 0, 255);
    if (f->n) fill_rect(14, 26 - f->n * 9 / FLASK_FULL - 1, 7, f->n * 9 / FLASK_FULL + 1, stuff(f->mat), 215);
    words(29, 9, name, f->n ? TXT : TXT_DIM);
    meter(29, 22, w - 30, 4, f->n * (w - 30) / FLASK_FULL, f->n ? stuff(f->mat) : 0);
    if (P.draught_t) {
        const char *n = named(P.draught);
        int dw = text_width(n) + 14;
        if (dw < 76) dw = 76;
        frame(OUT_W - 4 - dw, 4, dw, 28, 215, false);
        words(OUT_W - 11 - text_width(n), 9, n, TXT_TEAL);
        meter(OUT_W - dw + 3, 22, dw - 14, 4, P.draught_t * (dw - 14) / (60 * 30), RGB(70, 170, 200));
    }
    if (S.flames) {                                              /* seven lamps: what is lit is what you carry */
        int x = OUT_W / 2 - 40;
        frame(x, 4, 80, 17, 200, false);
        for (int i = 0; i < NFLAME; i++) {
            static const char *const flame[9] = { "...#...", "..##...", "..###..", ".##o##.", ".#ooo#.", "##ooo##", "##ooo##", ".#####.", "..###.." };
            for (int j = 0; j < 9; j++)
                for (int k = 0; k < 7; k++) {
                    char p = flame[j][k];
                    if (p == '.') continue;
                    bool lit = i < S.flames;
                    dot(x + 6 + i * 10 + k, 8 + j, lit ? 255 : 58, lit ? (p == 'o' ? 232 : 120) : 50, lit ? (p == 'o' ? 140 : 36) : 90, 255);
                }
        }
    }
    (void)buf;
    if (P.hp < 100) {
        frame(108, 220, 104, 16, 215, false);
        gem(116, 228, RGB(255, 150, 50));
        meter(124, 226, 80, 4, (P.hp < 0 ? 0 : P.hp) * 80 / 100, P.hp < 35 && (frames & 16) ? RGB(255, 220, 120) : RGB(242, 112, 30));
    }
}

void render_frame(uint32_t *out)
{
    fb = out;
    static int room = -1, was_state = -1, fade, book_t;
    static bool was_ground = true;
    if (state != was_state) { if (was_state == ST_TITLE) fade = 24; was_state = state; }
    /* follow the game's eye smoothly, pixel by pixel */
    float tx = camx * CELL, ty = camy * CELL;
    if (room != S.room || fabsf(tx - vx) > 100 || fabsf(ty - vy) > 100) {
        if (room != S.room) { repaint = 1; fade = fade > 14 ? fade : 14; memset(dust, 0, sizeof dust); }
        room = S.room; vx = tx; vy = ty;
    } else { vx += (tx - vx) * .35f; vy += (ty - vy) * .35f; }
    float ox = vx, oy = vy;
    if (shake) { ox += rndn(5) - 2; oy += rndn(5) - 2; }
    ox = (float)(int)clampf(ox, 0, CW_PX - OUT_W);
    oy = (float)(int)clampf(oy, 0, CH_PX - OUT_H);
    bool titled = state == ST_TITLE;
    if (!titled) sync_cave((int)(ox / CELL), (int)(oy / CELL));

    float wx = P.x * (float)CELL / 256 - ox, wy = P.y * (float)CELL / 256 - oy + 2;
    float lx = wx, ly = wy - 13;
    if (titled) { lx = OUT_W / 2; ly = 60; }
    nlamp = 0;
    for (int i = 0; !titled && i < NITEM; i++) {
        const Item *it = &items[i];
        if (!it->on) continue;
        float x = it->x * CELL - ox, y = it->y * CELL - oy;
        if (it->type == T_LANTERN && (S.lit >> S.room & 1)) lamp(x, y - 22, 105, .9f, .6f, .2f);
        else if (it->type == T_FLAME) lamp(x, y - 15, 85, 1.0f, .5f, .15f);
        else if (it->type == T_RELIC || it->type == T_PAGE) lamp(x, y - 10, 45, .2f, .5f, .55f);
    }
    for (int y = 8; !titled && y < VH; y += 24)
        for (int x = 8; x < VW; x += 24) {
            int cx = (int)(ox / CELL) + x, cy = (int)(oy / CELL) + y;
            if (inside(cx, cy) && (mat[cy][cx] == M_LAVA || mat[cy][cx] == M_FIRE))
                lamp(x * CELL, y * CELL, 75, .7f, .3f, .08f);
        }
    build_light(lx, ly);
    int region = titled ? 0 : (S.room / MAPW) % 6;
    if (titled) scene(160 + 60 * sinf(frames * .004f), 40 + frames % 4096 * .05f, 0, false);
    else scene(ox, oy, region, true);

    if (!titled) {
        dreams(ox, oy, lx, ly);
        items_draw(ox, oy);
        bool running = P.ground && (P.vx > 60 || P.vx < -60);
        int pose = !P.ground ? (P.vy < 0 ? 6 : 7) : running ? 2 + ((P.walk >> 2) & 3) : (frames >> 5) & 1;
        static const uint8_t black[3] = { 120, 90, 170 };
        bool small = drunk(M_THIMBLE), up = drunk(M_WINE);
        if (P.ground != was_ground && state == ST_PLAY) kick_dust(wx + ox, wy + oy, P.ground ? 8 : 5, P.ground ? 1.1f : .7f);
        if (running && !((frames >> 2) % 5) && (frames & 3) == 0) kick_dust(wx + ox - P.face * 4, wy + oy, 1, .6f);
        was_ground = P.ground;
        if (P.ground && !up) shadow(wx, wy, small ? 5 : 9);
        figure(im_wick, pose, wx, wy, P.face < 0, up, small ? .5f : 1, drunk(M_INK) ? black : 0, 255);
        glow(wx + (P.face < 0 ? 1 : -1), wy - (small ? 16 : 33) + sinf(frames * .2f), small ? 8 : 17, 90, 52, 14);
        draw_dust(ox, oy);
        if (P.digging) {
            int ax = P.aimx, ay = P.aimy, m = abs(ax) + abs(ay);
            for (int d = 14; m && d < 38; d += 3)
                blob(wx + ax * d / m + rndn(9) - 4, wy - 12 + ay * d / m + rndn(9) - 4, d < 25 ? 2 : 1.2f, 196, 154, 92, 255);
        }
        static const uint8_t spark[18][3] = { { 8, 8, 16 }, { 250, 248, 232 }, { 0 }, { 0 }, { 190, 180, 150 }, { 196, 154, 92 },
            { 0 }, { 242, 112, 30 }, { 255, 206, 82 }, { 228, 60, 108 }, { 0 }, { 0 }, { 138, 214, 218 }, { 0 },
            { 170, 224, 112 }, { 198, 142, 212 }, { 228, 60, 108 }, { 198, 168, 54 } };
        for (int i = 0; i < NBIT; i++) {
            const Bit *b = &bits[i];
            if (!b->t) continue;
            float x = b->x * (float)CELL / 256 - ox, y = b->y * (float)CELL / 256 - oy;
            const uint8_t *c = spark[b->color % 18];
            for (int k = 0; k < 4; k++)
                blob(x - b->vx * k * CELL / 700, y - b->vy * k * CELL / 700, (b->t > 12 ? 1.6f : 1.1f) - k * .15f,
                     c[0], c[1], c[2], 255 - k * 55);
        }
        air(region);
    }

    if (fade) { darken(fade * 256 / 16); fade--; }               /* a blink between places */

    if (book.open) book_t += book_t < 6;
    else book_t = 0;
    bool low = wy > 140;
    if (book.open) {
        darken(book_t * 26);
        draw_book((6 - book_t) * (6 - book_t));
    } else if (titled) title();
    else if (state == ST_END) {
        darken(110);
        logo(S.ended == 2 ? im_morning : im_rekindled, OUT_W / 2, 34);
        speech_at(S.ended == 2 ? "The sleeper sleeps. The Spire remembers you." : "Light, all at once. Something screams.", 100);
        int a = button(0, 0, "B", "wander on", false), b = button(0, 0, "Start", "another Spire", false);
        button(OUT_W / 2 - (a + b + 24) / 2, 210, "B", "wander on", true);
        button(OUT_W / 2 - (a + b + 24) / 2 + a + 24, 210, "Start", "another Spire", true);
    } else {
        hud();
        if (state == ST_PAUSE) {
            darken(120);
            frame(84, 76, 152, 90, 236, true);
            logo(im_paused, OUT_W / 2, 86);
            int w = button(0, 0, "Start", "carry on", false);
            button(OUT_W / 2 - w / 2, 126, "Start", "carry on", true);
            w = button(0, 0, "Select", "open the book", false);
            button(OUT_W / 2 - w / 2, 142, "Select", "open the book", true);
        } else {
            if (message_t) {
                int n = wrap(message, 0, 264, false, 0), h = n * LINE + 12;
                int w = n == 1 ? text_width(message) + 36 : 292;
                int y = 38 - (message_t > 200 ? (message_t - 200) : 0);
                if (message_t > 8 || (message_t & 1)) {
                    frame(OUT_W / 2 - w / 2, y, w, h, 220, true);
                    wrap(message, y + 7, 264, true, TXT);
                }
            }
            if (story) speech(story, low);
            else if (near_item >= 0 && items[near_item].on) {
                static const char *const verbs[] = { [T_SIGN] = "Read", [T_NPC] = "Speak", [T_BELL] = "Ring",
                                                     [T_LANTERN] = "Lantern", [T_LEVER] = "Try the lock" };
                int t = items[near_item].type;
                const char *verb = t <= T_SECRET && t < (int)(sizeof verbs / sizeof *verbs) && verbs[t] ? verbs[t] : "Look";
                /* just above whatever it is */
                int w = button(0, 0, "A", verb, false);
                int x = (int)(items[near_item].x * CELL - ox) - w / 2, y = (int)(items[near_item].y * CELL - oy) - 52;
                x = x < 6 ? 6 : x > OUT_W - 6 - w ? OUT_W - 6 - w : x;
                y = y < 36 ? 36 : y;
                frame(x - 5, y - 5, w + 10, 17, 215, false);
                button(x, y, "A", verb, true);
            }
        }
    }
    console_colour();
}
