/* The studio: plays a job written by compose.py (samples + notes) into three 44.1 kHz layers.
 * mix job out.bed out.band out.rush     (bed and band are stereo, rush is mono; all s16)
 * The three share one loudness curve, so bed + band is the finished record and the game may rebalance them. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE 44100.0
#define LAYERS 3

typedef struct { int32_t len, loop, loop_end; float *x; } Sample;
typedef struct {
    int32_t sample, layer;
    float start, dur, step, gain, pan, attack, hold, decay, sustain_db, release, cutoff, send, vib, echo;
} Note;

static void need(FILE *f, void *p, size_t n) { if (fread(p, 1, n, f) != n) { fprintf(stderr, "short job\n"); exit(1); } }

static float at(const Sample *s, double p)
{
    int i = (int)p;
    float f = (float)(p - i), v[4];
    for (int k = 0; k < 4; k++) {
        int j = i - 1 + k;
        if (s->loop_end && j >= s->loop_end) j -= s->loop_end - s->loop;
        v[k] = j < 0 || j >= s->len ? 0 : s->x[j];
    }
    return v[1] + .5f * f * (v[2] - v[0] + f * (2 * v[0] - 5 * v[1] + 4 * v[2] - v[3] + f * (3 * (v[1] - v[2]) + v[3] - v[0])));
}

/* a stone nave: a short silence, a few hard walls, then eight long lines that feed one another (a Hadamard
 * network), each losing its highs a little faster than its lows and breathing very slightly in length */
static void nave(const float *inl, const float *inr, float *outl, float *outr, int n)
{
    static const int len[8] = { 1559, 1867, 2203, 2539, 2887, 3301, 3733, 4177 };
    static const int tap[6] = { 1103, 1619, 2029, 2557, 3191, 3847 };
    static const float level[6] = { .42f, .36f, .31f, .26f, .21f, .17f };
    const int pre = 1650;
    float *line[8], low[8] = { 0 }, decay[8];
    int size[8], pos[8] = { 0 };
    for (int k = 0; k < 8; k++) {
        size[k] = len[k] + 40;
        line[k] = calloc(size[k], sizeof(float));
        decay[k] = powf(10, -3.f * len[k] / (float)(RATE * 4.2));
    }
    for (int i = 0; i < n; i++) {
        float early_l = 0, early_r = 0;
        for (int t = 0; t < 6; t++) {
            if (i >= tap[t]) early_l += (t & 1 ? inr : inl)[i - tap[t]] * level[t];
            if (i >= tap[t] + 211) early_r += (t & 1 ? inl : inr)[i - tap[t] - 211] * level[t];
        }
        float a = i >= pre ? inl[i - pre] : 0, b = i >= pre ? inr[i - pre] : 0, v[8];
        for (int k = 0; k < 8; k++) {
            float wobble = 14 * sinf((float)i * (.21f + k * .037f) * 6.2831853f / (float)RATE);
            float r = pos[k] - len[k] - wobble;
            while (r < 0) r += size[k];
            int j = (int)r;
            float f = r - j, y = line[k][j] * (1 - f) + line[k][(j + 1) % size[k]] * f;
            low[k] += (y - low[k]) * .48f;
            v[k] = low[k] * decay[k];
        }
        float wl = v[0] - v[2] + v[4] - v[6], wr = v[1] - v[3] + v[5] - v[7];
        for (int s = 1; s < 8; s <<= 1)
            for (int k = 0; k < 8; k++)
                if (!(k & s)) { float x = v[k], y = v[k + s]; v[k] = x + y; v[k + s] = x - y; }
        for (int k = 0; k < 8; k++) {
            line[k][pos[k]] = v[k] * .353553f + (k & 1 ? b : a) * .5f;
            if (++pos[k] == size[k]) pos[k] = 0;
        }
        outl[i] += wl * .42f + early_l * .3f;
        outr[i] += wr * .42f + early_r * .3f;
    }
    for (int k = 0; k < 8; k++) free(line[k]);
}

int main(int argc, char **argv)
{
    if (argc != 2 + LAYERS) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;
    int32_t ns, nn, loop_len;
    float delay;
    need(f, &loop_len, 4); need(f, &ns, 4); need(f, &delay, 4);
    Sample *s = calloc(ns, sizeof *s);
    for (int i = 0; i < ns; i++) {
        need(f, &s[i].len, 12);
        s[i].x = malloc(s[i].len * sizeof(float));
        int16_t *t = malloc(s[i].len * 2);
        need(f, t, s[i].len * 2);
        for (int j = 0; j < s[i].len; j++) s[i].x[j] = t[j] / 32768.f;
        free(t);
    }
    need(f, &nn, 4);
    int total = loop_len + (int)(8 * RATE);
    enum { L, R, SL, SR, E, CH };
    float *buf[LAYERS][CH];
    for (int m = 0; m < LAYERS; m++) for (int c = 0; c < CH; c++) buf[m][c] = calloc(total, sizeof(float));
    for (int q = 0; q < nn; q++) {
        Note n;
        need(f, &n, sizeof n);
        const Sample *w = &s[n.sample];
        int i0 = (int)(n.start * RATE);
        double p = 0;
        float l = cosf((n.pan + 1) * .785398f), r = sinf((n.pan + 1) * .785398f), y1 = 0, y2 = 0, db = 0;
        float k = n.cutoff > 0 && n.cutoff < RATE * .45 ? 1 - expf(-6.28318f * n.cutoff / (float)RATE) : 1;
        for (int i = 0; i0 + i < total; i++) {
            float t = i / (float)RATE, env;
            if (t < n.attack) env = t / n.attack;
            else {
                if (t > n.attack + n.hold && db < n.sustain_db) {
                    db += 100 / (n.decay * (float)RATE);
                    if (db > n.sustain_db) db = n.sustain_db;
                }
                env = powf(10, -db / 20);
            }
            if (t > n.dur) {
                float gone = (t - n.dur) * 100 / n.release;
                if (gone > 70) break;
                env *= powf(10, -gone / 20);
            }
            if (db > 80) break;
            if (w->loop_end) { while (p >= w->loop_end) p -= w->loop_end - w->loop; }
            else if (p >= w->len - 1) break;
            float v = at(w, p);
            y1 += (v - y1) * k; y2 += (y1 - y2) * k;
            v = y2 * env * n.gain;
            buf[n.layer][L][i0 + i] += v * l;
            buf[n.layer][R][i0 + i] += v * r;
            buf[n.layer][SL][i0 + i] += v * n.send * l;
            buf[n.layer][SR][i0 + i] += v * n.send * r;
            buf[n.layer][E][i0 + i] += v * n.echo;
            float bend = 1;
            if (n.vib > 0 && t > .18f) bend += n.vib * fminf(1, (t - .18f) * 3) * sinf(34.5f * t + q);
            p += n.step * bend;
        }
    }
    double cycles = floor(loop_len / RATE * .31 + .5), depth = .0018 * RATE;
    for (int m = 0; m < LAYERS; m++) {
        /* an echo that crosses from side to side, in time with the tune */
        int d = (int)(delay * RATE);
        float *tap[2] = { calloc(total, 4), calloc(total, 4) };
        float dull = 0;
        for (int i = d; i < total; i++) {
            dull += (buf[m][E][i - d] + tap[1][i - d] * .45f - dull) * .4f;
            tap[0][i] = dull;
            tap[1][i] = tap[0][i - d] * .6f;
            buf[m][L][i] += tap[0][i];
            buf[m][R][i] += tap[1][i];
            buf[m][SL][i] += tap[0][i] * .3f;
            buf[m][SR][i] += tap[1][i] * .3f;
        }
        nave(buf[m][SL], buf[m][SR], buf[m][L], buf[m][R], total);
        for (int c = 0; c < 2; c++) {
            /* what rings on past the end belongs to the start of the next time round */
            for (int i = loop_len; i < total; i++) buf[m][c][i - loop_len] += buf[m][c][i];
            float hp = 0, prev = 0;                                /* no rumble; run twice so the seam is true */
            for (int pass = 0; pass < 2; pass++)
                for (int i = 0; i < loop_len; i++) {
                    float x = buf[m][c][i];
                    hp = .9965f * (hp + x - prev); prev = x;
                    if (pass) buf[m][c][i] = hp;
                }
            /* a tape that does not run quite true; a whole number of sways, so that the loop still joins */
            float *copy = malloc(loop_len * sizeof *copy);
            memcpy(copy, buf[m][c], loop_len * sizeof *copy);
            for (int i = 0; i < loop_len; i++) {
                double phase = 6.2831853 * cycles * i / loop_len + c * .5;
                double p = i + loop_len - depth * (1 + sin(phase));
                int j = (int)p;
                float fr = (float)(p - j);
                buf[m][c][i] = copy[j % loop_len] * (1 - fr) + copy[(j + 1) % loop_len] * fr;
            }
            free(copy);
        }
    }
    /* glue: one gentle compressor for bed + band together, applied alike to every layer */
    double sum = 0;
    for (int i = 0; i < loop_len; i++)
        for (int c = 0; c < 2; c++) { float x = buf[0][c][i] + buf[1][c][i]; sum += x * x; }
    float rms = sqrtf(sum / (2 * loop_len)) + 1e-9f, pre = .15f / rms, env = 0;
    FILE *o[LAYERS];
    for (int m = 0; m < LAYERS; m++) if (!(o[m] = fopen(argv[2 + m], "wb"))) return 1;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < loop_len; i++) {
            float peak = fmaxf(fabsf(buf[0][0][i] + buf[1][0][i]), fabsf(buf[0][1][i] + buf[1][1][i])) * pre;
            env += (peak - env) * (peak > env ? .003f : .00009f);
            if (!pass) continue;
            float g = (env > .34f ? powf(env / .34f, -.4f) : 1) * pre * 1.15f;
            for (int m = 0; m < LAYERS; m++) {
                int16_t out[2];
                for (int c = 0; c < 2; c++) {
                    float v = buf[m][c][i] * g, a = fabsf(v);
                    if (a > .8f) v = copysignf(.8f + .19f * tanhf((a - .8f) / .19f), v);
                    out[c] = (int16_t)(v * 32700);
                }
                if (m == 2) { out[0] = (int16_t)((out[0] + out[1]) / 2); fwrite(out, 2, 1, o[m]); }
                else fwrite(out, 2, 2, o[m]);
            }
        }
    for (int m = 0; m < LAYERS; m++) fclose(o[m]);
    printf("  mixed %.0f s\n", loop_len / RATE);
    return 0;
}
