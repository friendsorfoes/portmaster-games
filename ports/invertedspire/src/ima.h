/* IMA ADPCM, one sample at a time. */
#ifndef IMA_H
#define IMA_H
typedef struct { int pred, index; } Ima;
static inline int ima_decode(Ima *s, int code)
{
    static const short step[89] = { 7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,
        118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,
        1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,
        12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767 };
    static const signed char adj[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
    int st = step[s->index], delta = st >> 3;
    if (code & 1) delta += st >> 2;
    if (code & 2) delta += st >> 1;
    if (code & 4) delta += st;
    int v = s->pred + (code & 8 ? -delta : delta);
    s->pred = v < -32767 ? -32767 : v > 32767 ? 32767 : v;
    int i = s->index + adj[code & 7];
    s->index = i < 0 ? 0 : i > 88 ? 88 : i;
    return s->pred;
}
#endif
