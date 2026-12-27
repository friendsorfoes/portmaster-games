/* The studio: models the shape lists from scene.py (and the stone textures) as solids, lights them and
 * photographs them. studio scene.txt art.bin
 * art.bin: repeated { char name[16]; int32 frames, w, h, ox, oy; uint8 rgba[frames*w*h*4] } */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SS 4
#define U (SS / 2)                 /* plate pixels per unit of the lighting distances */

typedef struct { int w, h; float *z, *r, *g, *b, *glow; uint8_t *in; } Plate;

static Plate plate(int w, int h)
{
    Plate p = { w, h, calloc(w * h, 4), calloc(w * h, 4), calloc(w * h, 4), calloc(w * h, 4), calloc(w * h, 4), calloc(w * h, 1) };
    return p;
}
static void drop(Plate *p) { free(p->z); free(p->r); free(p->g); free(p->b); free(p->glow); free(p->in); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* paint order decides colour, as it did in two dimensions; height only ever builds up */
static void put(Plate *p, int x, int y, float own, const int *c, int glow)
{
    int i = y * p->w + x;
    float z = own;
    if (p->in[i] && p->z[i] + fminf(own, 1.6f * U) * .35f > z) z = p->z[i] + fminf(own, 1.6f * U) * .35f;
    p->z[i] = z;
    p->r[i] = c[0] / 255.f; p->g[i] = c[1] / 255.f; p->b[i] = c[2] / 255.f;
    p->glow[i] = glow;
    p->in[i] = 1;
}

static float round_profile(float d, float radius)
{
    if (d >= radius) return radius;
    float t = radius - d;
    return sqrtf(radius * radius - t * t);
}

static void ellipse(Plate *p, float cx, float cy, float rx, float ry, const int *c, int glow)
{
    float depth = fminf(rx, ry) * .95f;
    for (int y = (int)(cy - ry) - 1; y <= (int)(cy + ry) + 1; y++)
        for (int x = (int)(cx - rx) - 1; x <= (int)(cx + rx) + 1; x++) {
            if (x < 0 || y < 0 || x >= p->w || y >= p->h) continue;
            float u = (x + .5f - cx) / rx, v = (y + .5f - cy) / ry, q = 1 - u * u - v * v;
            if (q > 0) put(p, x, y, depth * sqrtf(q), c, glow);
        }
}
static float seg(float px, float py, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
    float t = l > 0 ? clampf(((px - ax) * dx + (py - ay) * dy) / l, 0, 1) : 0;
    return hypotf(px - ax - dx * t, py - ay - dy * t);
}
static void capsule(Plate *p, float ax, float ay, float bx, float by, float r, const int *c, int glow)
{
    for (int y = (int)(fminf(ay, by) - r) - 1; y <= (int)(fmaxf(ay, by) + r) + 1; y++)
        for (int x = (int)(fminf(ax, bx) - r) - 1; x <= (int)(fmaxf(ax, bx) + r) + 1; x++) {
            if (x < 0 || y < 0 || x >= p->w || y >= p->h) continue;
            float d = seg(x + .5f, y + .5f, ax, ay, bx, by);
            if (d < r) put(p, x, y, sqrtf(r * r - d * d), c, glow);
        }
}
static void polygon(Plate *p, const float *pt, int n, const int *c, int glow)
{
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, area = 0, per = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        x0 = fminf(x0, pt[i * 2]); x1 = fmaxf(x1, pt[i * 2]); y0 = fminf(y0, pt[i * 2 + 1]); y1 = fmaxf(y1, pt[i * 2 + 1]);
        area += pt[i * 2] * pt[j * 2 + 1] - pt[j * 2] * pt[i * 2 + 1];
        per += hypotf(pt[j * 2] - pt[i * 2], pt[j * 2 + 1] - pt[i * 2 + 1]);
    }
    float bevel = fminf(fabsf(area) / (per > 0 ? per : 1) * 1.3f, 6.5f * U);
    for (int y = (int)y0 - 1; y <= (int)y1 + 1; y++)
        for (int x = (int)x0 - 1; x <= (int)x1 + 1; x++) {
            if (x < 0 || y < 0 || x >= p->w || y >= p->h) continue;
            float px = x + .5f, py = y + .5f, d = 1e9f;
            int in = 0;
            for (int i = 0, j = n - 1; i < n; j = i++) {
                float ax = pt[i * 2], ay = pt[i * 2 + 1], bx = pt[j * 2], by = pt[j * 2 + 1];
                if ((ay > py) != (by > py) && px < (bx - ax) * (py - ay) / (by - ay) + ax) in = !in;
                d = fminf(d, seg(px, py, ax, ay, bx, by));
            }
            if (in) put(p, x, y, round_profile(d, bevel > 1 ? bevel : 1) * .8f, c, glow);
        }
}

/* smooth value noise, wrapping every `per` cells */
static float hashf(int x, int y, int s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h >> 8 & 0xffff) / 65535.f;
}
static float noise(float x, float y, int per, int s)
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    int a = ((ix % per) + per) % per, b = (a + 1) % per, c = ((iy % per) + per) % per, d = (c + 1) % per;
    float u = hashf(a, c, s) + (hashf(b, c, s) - hashf(a, c, s)) * fx;
    float v = hashf(a, d, s) + (hashf(b, d, s) - hashf(a, d, s)) * fx;
    return u + (v - u) * fy;
}

/* light the plate and shrink it into rgba */
static void photograph(const Plate *p, uint8_t *out, int w, int h, int wrap, int outline, float grain)
{
    float *col = calloc(p->w * p->h, 16);
    const float kx = -.52f, ky = -.62f, kz = .59f;                  /* key light: up and to the left, in front */
#define AT(a, x, y) p->a[(wrap ? (((y) + p->h) % p->h) : (y) < 0 ? 0 : (y) >= p->h ? p->h - 1 : (y)) * p->w + \
                        (wrap ? (((x) + p->w) % p->w) : (x) < 0 ? 0 : (x) >= p->w ? p->w - 1 : (x))]
    for (int y = 0; y < p->h; y++)
        for (int x = 0; x < p->w; x++) {
            int i = y * p->w + x;
            if (!p->in[i]) continue;
            float z = p->z[i];
            float gx = (AT(z, x + 2, y) - AT(z, x - 2, y)) / 4, gy = (AT(z, x, y + 2) - AT(z, x, y - 2)) / 4;
            if (grain > 0) {
                float e = 1.5f;
                gx += grain * (noise((x + e) / 4.f, y / 4.f, p->w / 4, 5) - noise((x - e) / 4.f, y / 4.f, p->w / 4, 5));
                gy += grain * (noise(x / 4.f, (y + e) / 4.f, p->w / 4, 5) - noise(x / 4.f, (y - e) / 4.f, p->w / 4, 5));
            }
            float nx = -gx, ny = -gy, nz = 1, l = sqrtf(nx * nx + ny * ny + nz * nz);
            nx /= l; ny /= l; nz /= l;
            float diff = fmaxf(0, nx * kx + ny * ky + nz * kz);
            float fill = fmaxf(0, nx * .75f + ny * .25f + nz * .25f);
            /* hollows are dim, and things in front cast a shadow down and to the right */
            float around = 0, shadow = 1;
            for (int k = 0; k < 8; k++) {
                float a = k * .785398f;
                int r = 4 * U;
                around += fmaxf(0, AT(z, x + (int)(cosf(a) * r), y + (int)(sinf(a) * r)) - z);
            }
            float ao = clampf(1 - around / (8 * 5.f * U), .45f, 1);
            for (int s = 2; s < 9 * U; s += 2)
                if (AT(z, x + (int)(kx * s), y + (int)(ky * s)) > z + s * .85f) { shadow = .55f; break; }
            float hx = kx, hy = ky, hz = kz + 1, hl = sqrtf(hx * hx + hy * hy + hz * hz);
            float spec = powf(fmaxf(0, (nx * hx + ny * hy + nz * hz) / hl), 22) * .38f * shadow;
            float rim = powf(1 - nz, 2.2f) * (nx > 0 ? nx : 0);
            float base[3] = { p->r[i], p->g[i], p->b[i] };
            static const float key[3] = { 1.30f, 1.17f, 1.02f }, amb[3] = { .50f, .46f, .64f },
                               back[3] = { .26f, .16f, .46f }, edge[3] = { .25f, .55f, .70f };
            for (int c = 0; c < 3; c++) {
                float v = base[c] * (amb[c] * ao + key[c] * diff * shadow + back[c] * fill) + spec * key[c] * .6f +
                          rim * edge[c] * .8f;
                if (p->glow[i] > 0) v = base[c] * (1.05f + .2f * nz) + .05f;
                col[i * 4 + c] = clampf(v, 0, 1);
            }
            col[i * 4 + 3] = 1;
        }
#undef AT
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float s[4] = { 0 };
            for (int j = 0; j < SS; j++)
                for (int i = 0; i < SS; i++) {
                    const float *c = &col[((y * SS + j) * p->w + x * SS + i) * 4];
                    for (int k = 0; k < 3; k++) s[k] += c[k] * c[3];
                    s[3] += c[3];
                }
            uint8_t *o = &out[(y * w + x) * 4];
            for (int k = 0; k < 3; k++) o[k] = s[3] > 0 ? (uint8_t)(clampf(s[k] / s[3], 0, 1) * 255) : 0;
            o[3] = s[3] * 2 >= SS * SS ? 255 : 0;                 /* no soft edges */
        }
    if (outline) {                                       /* a thin line of ink, as before */
        uint8_t *a = malloc(w * h);
        for (int i = 0; i < w * h; i++) a[i] = out[i * 4 + 3];
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int best = 0;
                for (int j = -1; j <= 1; j++)
                    for (int i = -1; i <= 1; i++) {
                        int u = x + i, v = y + j, d = i * i + j * j;
                        if (u < 0 || v < 0 || u >= w || v >= h || d > 1) continue;
                        int s = a[v * w + u];
                        if (s > best) best = s;
                    }
                uint8_t *o = &out[(y * w + x) * 4];
                int own = a[y * w + x], total = own + best * (255 - own) / 255;
                if (total) for (int k = 0; k < 3; k++) {
                    static const int ink[3] = { 9, 8, 18 };
                    o[k] = (o[k] * own + ink[k] * (total - own)) / total;
                }
                o[3] = total;
            }
        free(a);
    }
    free(col);
}

static FILE *art;
static void header(const char *name, int frames, int w, int h, int ox, int oy)
{
    char n[16] = { 0 };
    strncpy(n, name, 15);
    int32_t v[5] = { frames, w, h, ox, oy };
    fwrite(n, 16, 1, art);
    fwrite(v, 4, 5, art);
}

/* ------------------------------------------------------------------ stone, earth, sand, brick and timber */
#define TEX 320
static void texture(const char *name, int kind)
{
    Plate p = plate(TEX * U, TEX * U);
    int n = kind == 1 ? 9 : kind == 2 ? 4 : 6;
    float px[100], py[100];
    for (int i = 0; i < n * n; i++) {
        int gx = i % n, gy = i / n;
        px[i] = (gx + (gy & 1) * .5f + (hashf(i, kind, 1) - .5f) * .6f) * p.w / n;
        py[i] = (gy + (hashf(i, kind, 2) - .5f) * .6f) * p.w / n;
    }
    for (int y = 0; y < p.h; y++)
        for (int x = 0; x < p.w; x++) {
            int c[3], i = y * p.w + x;
            float u = x / (float)U, v = y / (float)U;
            float fine = noise(u / 4, v / 4, TEX / 4, 9), big = noise(u / 20, v / 20, TEX / 20, 11);
            float z = 0, shade = .8f + big * .3f + fine * .14f;
            const int *base;
            static const int rock[3] = { 62, 80, 104 }, dirt[3] = { 92, 64, 47 }, bed[3] = { 52, 56, 70 },
                             sand[3] = { 168, 134, 82 }, brick[3] = { 84, 90, 110 }, wood[3] = { 108, 74, 50 };
            if (kind == 3) {                               /* sand: fine ripples */
                base = sand;
                z = (sinf((v + noise(u / 30, v / 30, TEX / 30, 3) * 26) * 6.2831853f / 16) * 1.6f + fine * 3) * U;
            } else if (kind == 4) {                        /* dressed blocks in courses */
                base = brick;
                float row = floorf(v / 20), su = u + (((int)row) & 1) * 20;
                float dx = fmodf(su, 40), dy = fmodf(v, 20);
                float d = fminf(fminf(dx, 40 - dx), fminf(dy, 20 - dy));
                z = round_profile(fmaxf(0, d - .8f) * U, 5 * U) + fine * 2 * U;
                shade *= .85f + hashf((int)(su / 40) % 8, (int)row, 4) * .3f;
                if (d < 1) shade *= .3f;
            } else if (kind == 5) {                        /* planks */
                base = wood;
                float dy = fmodf(v, 16);
                float d = fminf(dy, 16 - dy);
                z = round_profile(d * U, 4 * U) + noise(u / 16, v / 2, TEX / 2, 7) * 2 * U;
                shade *= .75f + noise(u / 20, v / 1.6f, TEX, 8) * .55f;
                if (d < .9f) shade *= .3f;
            } else {                                       /* irregular blocks */
                base = kind == 0 ? rock : kind == 1 ? dirt : bed;
                float wx = x + (noise(u / 10, v / 10, TEX / 10, 21) - .5f) * 14 * U;
                float wy = y + (noise(u / 10, v / 10, TEX / 10, 22) - .5f) * 14 * U;
                float best = 1e18f, second = 1e18f;
                int who = 0;
                for (int k = 0; k < n * n; k++) {
                    float dx = fabsf(wx - px[k]), dy = fabsf(wy - py[k]);
                    dx = fminf(dx, fabsf(p.w - dx)); dy = fminf(dy, fabsf(p.w - dy)) * 1.3f;
                    float d = dx * dx + dy * dy;
                    if (d < best) { second = best; best = d; who = k; }
                    else if (d < second) second = d;
                }
                float edge = sqrtf(second) - sqrtf(best);
                z = round_profile(edge * .55f, 8 * U) + (big * 3 + fine * 1.6f) * U;
                shade *= .8f + hashf(who, kind, 6) * .4f;
                if (edge < 2.4f * U) shade *= .35f + edge / (2.4f * U) * .5f;
            }
            for (int k = 0; k < 3; k++) c[k] = (int)fminf(255, base[k] * shade);
            p.z[i] = z; p.r[i] = c[0] / 255.f; p.g[i] = c[1] / 255.f; p.b[i] = c[2] / 255.f; p.in[i] = 1;
        }
    uint8_t *out = malloc(TEX / 2 * TEX / 2 * 4);
    photograph(&p, out, TEX / 2, TEX / 2, 1, 0, .5f);
    header(name, 1, TEX / 2, TEX / 2, 0, 0);
    fwrite(out, TEX / 2 * TEX / 2 * 4, 1, art);
    free(out);
    drop(&p);
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    FILE *in = fopen(argv[1], "r");
    art = fopen(argv[2], "wb");
    if (!in || !art) return 1;
    char tag[8], name[32];
    while (fscanf(in, "%7s", tag) == 1 && tag[0] == 'I') {
        int frames, w, h, ox, oy, flags;
        float scale;
        if (fscanf(in, "%31s %d %d %d %d %d %f %d", name, &frames, &w, &h, &ox, &oy, &scale, &flags) != 8) return 1;
        int wrap = flags & 1, ow = (int)(w * scale + .5f), oh = (int)(h * scale + .5f), pad = wrap ? 0 : 3;
        float k = scale * SS;
        header(name, frames, ow + pad * 2, oh + pad * 2, (int)(ox * scale + .5f) + pad, (int)(oy * scale + .5f) + pad);
        for (int f = 0; f < frames; f++) {
            int ops;
            if (fscanf(in, " F %d", &ops) != 1) return 1;
            Plate p = plate((ow + pad * 2) * SS, (oh + pad * 2) * SS);
            float off = pad * SS;
            for (int o = 0; o < ops; o++) {
                char kind[4];
                int c[3], glow;
                if (fscanf(in, "%3s %d %d %d %d", kind, &c[0], &c[1], &c[2], &glow) != 5) return 1;
                float v[128];
                int n = kind[0] == 'P' ? 0 : kind[0] == 'E' ? 4 : 5;
                if (kind[0] == 'P') { if (fscanf(in, "%d", &n) != 1 || n > 64) return 1; n *= 2; }
                for (int i = 0; i < n; i++) if (fscanf(in, "%f", &v[i]) != 1) return 1;
                for (int ty = wrap ? -1 : 0; ty <= (wrap ? 1 : 0); ty++)
                    for (int tx = wrap ? -1 : 0; tx <= (wrap ? 1 : 0); tx++) {
                        float sx = tx * p.w + off, sy = ty * p.h + off;
                        if (kind[0] == 'E') ellipse(&p, v[0] * k + sx, v[1] * k + sy, v[2] * k, v[3] * k, c, glow);
                        else if (kind[0] == 'C')
                            capsule(&p, v[0] * k + sx, v[1] * k + sy, v[2] * k + sx, v[3] * k + sy, v[4] * k, c, glow);
                        else {
                            float q[128];
                            for (int i = 0; i < n; i += 2) { q[i] = v[i] * k + sx; q[i + 1] = v[i + 1] * k + sy; }
                            polygon(&p, q, n / 2, c, glow);
                        }
                    }
            }
            uint8_t *out = malloc((size_t)(ow + pad * 2) * (oh + pad * 2) * 4);
            photograph(&p, out, ow + pad * 2, oh + pad * 2, wrap, !(flags & 2), flags & 1 ? .14f : .08f);
            fwrite(out, (size_t)(ow + pad * 2) * (oh + pad * 2) * 4, 1, art);
            free(out);
            drop(&p);
        }
        fprintf(stderr, "%s ", name);
    }
    static const char *const names[6] = { "tx_rock", "tx_dirt", "tx_bed", "tx_sand", "tx_brick", "tx_wood" };
    for (int i = 0; i < 6; i++) texture(names[i], i);
    fclose(art);
    fprintf(stderr, "textures\n");
    return 0;
}
