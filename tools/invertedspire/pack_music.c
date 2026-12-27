/* Packs the mixed tunes (16-bit PCM) to IMA ADPCM, a quarter of the size. pack_music indir outdir
 * Each file: int32 frames, then the decoder's state at the top of the loop (pred and index, twice), then the
 * codes: bed and band one byte a frame (left low, right high), rush two frames a byte.
 * Each code is chosen by looking one sample ahead, which is audibly cleaner than the usual encoder. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../ports/invertedspire/src/ima.h"

static double sig, noise;
static int encode(Ima *s, int want, int next)
{
    double best = 1e30;
    int code = 0;
    for (int a = 0; a < 16; a++) {
        Ima t = *s;
        double e = want - ima_decode(&t, a), cost = e * e;
        if (cost >= best) continue;
        double second = 1e30;
        for (int b = 0; b < 16; b++) {
            Ima u = t;
            double f = next - ima_decode(&u, b);
            if (f * f < second) second = f * f;
        }
        if (cost + second * .7 < best) { best = cost + second * .7; code = a; }
    }
    int got = ima_decode(s, code);
    sig += (double)want * want;
    noise += (double)(want - got) * (want - got);
    return code;
}
static int16_t *load(const char *path, int *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END);
    long bytes = ftell(f);
    rewind(f);
    int16_t *p = calloc(bytes / 2 + 4, 2);
    if (fread(p, 2, bytes / 2, f) != (size_t)(bytes / 2)) exit(1);
    fclose(f);
    *n = bytes / 2;
    return p;
}
int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    static const char *const layer[3] = { "bed", "band", "rush" };
    for (int tune = 0; tune < 7; tune++)
        for (int m = 0; m < 3; m++) {
            int rush = m == 2, n;
            char path[512];
            snprintf(path, sizeof path, "%s/%d.%s", argv[1], tune, layer[m]);
            int16_t *x = load(path, &n);
            int32_t frames = rush ? n & ~1 : n / 2;
            snprintf(path, sizeof path, "%s/%d.%s", argv[2], tune, layer[m]);
            FILE *f = fopen(path, "wb");
            Ima l = { 0, 0 }, r = { 0, 0 };
            /* learn how the loop ends, so that it can start the same way: no tick at the join */
            for (int i = 0; i < frames; i++) {
                if (rush) encode(&l, x[i], x[i + 1]);
                else { encode(&l, x[i * 2], x[i * 2 + 2]); encode(&r, x[i * 2 + 1], x[i * 2 + 3]); }
            }
            int32_t head[5] = { frames, l.pred, l.index, r.pred, r.index };
            fwrite(head, 4, 5, f);
            sig = noise = 1;
            if (rush)
                for (int i = 0; i < frames; i += 2) {
                    int a = encode(&l, x[i], x[i + 1]);
                    int b = encode(&l, x[i + 1], x[i + 2]);
                    fputc(a | b << 4, f);
                }
            else
                for (int i = 0; i < frames; i++) {
                    int a = encode(&l, x[i * 2], x[i * 2 + 2]);
                    int b = encode(&r, x[i * 2 + 1], x[i * 2 + 3]);
                    fputc(a | b << 4, f);
                }
            fclose(f);
            free(x);
            printf("%s: signal to noise %.1f dB\n", path, 10 * log10(sig / noise));
        }
    return 0;
}
