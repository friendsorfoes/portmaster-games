/* Falling-sand cellular automaton. Only awake 16x16 chunks near the camera run. */
#include <string.h>
#include "game.h"

uint8_t mat[WH][WW] __attribute__((aligned(4)));
uint8_t life[WH][WW];
static uint8_t stamp[WH][WW];
static uint8_t awake[CH][CW], next_awake[CH][CW];
static uint8_t tick;
static uint32_t seed = 0x1234567;

void rnd_seed(uint32_t s) { seed = s ? s : 1; }

uint32_t rnd(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

void sim_clear(void)
{
    memset(mat, 0, sizeof mat);
    memset(life, 0, sizeof life);
    memset(stamp, 0, sizeof stamp);
    memset(awake, 0, sizeof awake);
    memset(next_awake, 1, sizeof next_awake);
}

HOT void sim_wake(int x, int y)
{
    int cx = x / CHUNK, cy = y / CHUNK;
    next_awake[cy][cx] = 1;
    if ((x & 15) == 0 && cx > 0) next_awake[cy][cx - 1] = 1;
    if ((x & 15) == 15 && cx < CW - 1) next_awake[cy][cx + 1] = 1;
    if ((y & 15) == 0 && cy > 0) next_awake[cy - 1][cx] = 1;
    if ((y & 15) == 15 && cy < CH - 1) next_awake[cy + 1][cx] = 1;
}

static uint8_t start_life(int m)
{
    if (m == M_FIRE) return 12 + rndn(20);
    if (m == M_SMOKE) return 30 + rndn(40);
    if (m == M_STEAM) return 60 + rndn(80);
    return 0;
}

void sim_set(int x, int y, int m)
{
    if (!inside(x, y) || mat[y][x] == M_BEDROCK) return;
    mat[y][x] = m;
    life[y][x] = start_life(m);
    sim_wake(x, y);
}

void sim_blob(int x, int y, int r, int m)
{
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i * i + j * j <= r * r && inside(x + i, y + j) && mat[y + j][x + i] == M_EMPTY)
                sim_set(x + i, y + j, m);
}

/* heavier liquids sink through lighter ones; 0 for anything that is not a liquid */
static inline int density(int m)
{
    static const uint8_t weight[M_COUNT] = {
        [M_OIL] = 1, [M_DREAM] = 2, [M_MOON] = 2, [M_WATER] = 3, [M_BLOOD] = 3, [M_WINE] = 3, [M_INK] = 3,
        [M_THIMBLE] = 3, [M_SLUDGE] = 4, [M_BRINE] = 4, [M_VITRIOL] = 4, [M_HONEY] = 5, [M_LAVA] = 6, [M_QUICK] = 7 };
    return weight[m];
}

static inline void swap_cells(int x, int y, int nx, int ny)
{
    uint8_t m = mat[y][x], l = life[y][x];
    mat[y][x] = mat[ny][nx];
    life[y][x] = life[ny][nx];
    mat[ny][nx] = m;
    life[ny][nx] = l;
    stamp[ny][nx] = tick;
    stamp[y][x] = tick;
    sim_wake(x, y);
    sim_wake(nx, ny);
}

/* can a falling cell of material m move into (x,y)? */
static inline bool yields(int m, int x, int y)
{
    int o = mat[y][x];
    if (o == M_EMPTY || o == M_SMOKE || o == M_STEAM || o == M_FIRE) return true;
    int od = density(o);
    if (!od) return false;
    int md = density(m);
    return md ? md > od : rndn(3) == 0;   /* powders sink slowly */
}

static const int8_t NX[4] = { 1, -1, 0, 0 };
static const int8_t NY[4] = { 0, 0, 1, -1 };

/* what two substances do to each other where they touch; the flasks make the rest */
static bool react(int x, int y, int m)
{
    int k = rnd() >> 30;
    int nx = x + NX[k], ny = y + NY[k];
    int o = mat[ny][nx];
    switch (m) {
    case M_FIRE:
    case M_LAVA:
        if (o == M_WATER || o == M_BLOOD || o == M_BRINE || o == M_MOON) {
            sim_set(nx, ny, M_STEAM);
            sim_set(x, y, m == M_LAVA ? M_ROCK : M_STEAM);
            return true;
        }
        if ((o == M_OIL || o == M_INK) && rndn(2) == 0) sim_set(nx, ny, M_FIRE);
        else if (o == M_WOOD && rndn(14) == 0) sim_set(nx, ny, M_FIRE);
        else if (o == M_MOSS && rndn(3) == 0) sim_set(nx, ny, M_FIRE);
        else if (o == M_HONEY && rndn(12) == 0) sim_set(nx, ny, M_SMOKE);
        break;
    case M_VITRIOL:
        if ((o == M_DIRT || o == M_WOOD || o == M_MOSS || o == M_SAND) && rndn(10) == 0) {
            sim_set(nx, ny, M_EMPTY);
            if (rndn(3) == 0) { sim_set(x, y, M_SMOKE); return true; }
        }
        sim_wake(x, y);
        break;
    case M_WATER:
        if (o == M_MOSS && rndn(200) == 0 && mat[y - 1][x] == M_EMPTY) sim_set(x, y, M_MOSS);
        if (o == M_SLUDGE && rndn(8) == 0) sim_set(nx, ny, M_WATER);
        break;
    }
    /* this Well's own alchemy: two that touch may marry (heaps of sand and salt are left alone) */
    if ((is_liquid(o) || o == M_ASH) && o != m && rndn(8) == 0)
        for (int i = 0; i < NRECIPE; i++)
            if ((recipes[i].a == m && recipes[i].b == o) || (recipes[i].b == m && recipes[i].a == o)) {
                sim_set(nx, ny, recipes[i].out);
                sim_set(x, y, recipes[i].out);
                return true;
            }
    return false;
}

static HOT void update_cell(int x, int y)
{
    int m = mat[y][x];
    if (is_powder(m)) {
        if (yields(m, x, y + 1)) { swap_cells(x, y, x, y + 1); return; }
        int d = (rnd() & 0x80000000u) ? 1 : -1;
        if (yields(m, x + d, y + 1)) swap_cells(x, y, x + d, y + 1);
        else if (yields(m, x - d, y + 1)) swap_cells(x, y, x - d, y + 1);
        return;
    }
    if (is_liquid(m)) {
        if (react(x, y, m)) return;
        if (m == M_LAVA || m == M_HONEY) {
            if (mat[y + 1][x] == M_EMPTY || mat[y][x - 1] == M_EMPTY || mat[y][x + 1] == M_EMPTY) sim_wake(x, y);
            if (rndn(3)) return;              /* thick and slow */
        }
        if (yields(m, x, y + 1)) { swap_cells(x, y, x, y + 1); return; }
        int d = (rnd() & 0x80000000u) ? 1 : -1;
        if (yields(m, x + d, y + 1)) { swap_cells(x, y, x + d, y + 1); return; }
        if (yields(m, x - d, y + 1)) { swap_cells(x, y, x - d, y + 1); return; }
        /* Sideways only to reach a drop, or when pushed from above: otherwise a pool lies still and sleeps. */
        bool pushed = is_liquid(mat[y - 1][x]);
        for (int s = 0; s < 2; s++, d = -d) {
            int far = 0;
            for (int i = 1; i <= 4; i++) {
                if ((unsigned)(x + d * i) >= WW || mat[y][x + d * i] != M_EMPTY) break;
                far = i;
                if (mat[y + 1][x + d * i] == M_EMPTY) { swap_cells(x, y, x + d * i, y); return; }
            }
            if (far && pushed) { swap_cells(x, y, x + d * far, y); return; }
        }
        return;
    }
    switch (m) {
    case M_FIRE: {
        sim_wake(x, y);
        if (react(x, y, m)) return;
        if (life[y][x] <= 1) {
            sim_set(x, y, rndn(3) == 0 ? M_SMOKE : M_EMPTY);
            return;
        }
        life[y][x]--;
        if (rndn(3) == 0) {
            int nx = x + rndn(3) - 1;
            if (mat[y - 1][nx] == M_EMPTY) swap_cells(x, y, nx, y - 1);
        }
        return;
    }
    case M_SMOKE:
    case M_STEAM: {
        sim_wake(x, y);
        if (life[y][x] <= 1) {
            sim_set(x, y, m == M_STEAM && rndn(4) == 0 ? M_WATER : M_EMPTY);
            return;
        }
        life[y][x]--;
        int nx = x + rndn(3) - 1;
        if (mat[y - 1][nx] == M_EMPTY) swap_cells(x, y, nx, y - 1);
        else if (mat[y][nx] == M_EMPTY) swap_cells(x, y, nx, y);
        return;
    }
    default:
        return;
    }
}

HOT void sim_step(int x0, int y0, int x1, int y1)
{
    int cx0 = x0 / CHUNK, cx1 = x1 / CHUNK, cy0 = y0 / CHUNK, cy1 = y1 / CHUNK;
    if (cx0 < 0) cx0 = 0;
    if (cy0 < 0) cy0 = 0;
    if (cx1 >= CW) cx1 = CW - 1;
    if (cy1 >= CH) cy1 = CH - 1;
    for (int cy = cy0; cy <= cy1; cy++)
        for (int cx = cx0; cx <= cx1; cx++) {
            awake[cy][cx] = next_awake[cy][cx];
            next_awake[cy][cx] = 0;
        }
    tick++;
    if (!tick) { memset(stamp, 0, sizeof stamp); tick = 1; }
    bool ltr = tick & 1;
    for (int cy = cy1; cy >= cy0; cy--) {
        for (int y = cy * CHUNK + CHUNK - 1; y >= cy * CHUNK; y--) {
            if (y < 2 || y >= WH - 2) continue;
            for (int i = 0; i <= cx1 - cx0; i++) {
                int cx = ltr ? cx0 + i : cx1 - i;
                if (!awake[cy][cx]) continue;
                for (int j = 0; j < CHUNK; j++) {
                    int x = cx * CHUNK + (ltr ? j : CHUNK - 1 - j);
                    if (x < 2 || x >= WW - 2) continue;
                    if (mat[y][x] >= M_FIRE && stamp[y][x] != tick) update_cell(x, y);
                }
            }
        }
    }
}
