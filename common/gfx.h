#pragma once
#include <stdint.h>

#define SCREEN_W 320
#define SCREEN_H 240

static inline void rect(uint32_t *cv, int x, int y, int w, int h, uint32_t col)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            cv[(y + j) * SCREEN_W + x + i] = col;
}

/* 5x7 font, one byte per row, bit 4 = leftmost pixel. */
static const uint8_t gfx_font[][8] = {
 {'A',14,17,17,31,17,17,17},{'B',30,17,17,30,17,17,30},{'C',14,17,16,16,16,17,14},
 {'D',30,17,17,17,17,17,30},{'E',31,16,16,30,16,16,31},{'F',31,16,16,30,16,16,16},
 {'G',14,17,16,23,17,17,15},{'H',17,17,17,31,17,17,17},{'I',14,4,4,4,4,4,14},
 {'J',7,2,2,2,2,18,12},{'K',17,18,20,24,20,18,17},{'L',16,16,16,16,16,16,31},
 {'M',17,27,21,21,17,17,17},{'N',17,25,21,19,17,17,17},{'O',14,17,17,17,17,17,14},
 {'P',30,17,17,30,16,16,16},{'Q',14,17,17,17,21,18,13},{'R',30,17,17,30,20,18,17},
 {'S',15,16,16,14,1,1,30},{'T',31,4,4,4,4,4,4},{'U',17,17,17,17,17,17,14},
 {'V',17,17,17,17,17,10,4},{'W',17,17,17,21,21,21,10},{'X',17,17,10,4,10,17,17},
 {'Y',17,17,10,4,4,4,4},{'Z',31,1,2,4,8,16,31},
 {'0',14,17,19,21,25,17,14},{'1',4,12,4,4,4,4,14},{'2',14,17,1,2,4,8,31},
 {'3',30,1,1,14,1,1,30},{'4',2,6,10,18,31,2,2},{'5',31,16,30,1,1,17,14},
 {'6',6,8,16,30,17,17,14},{'7',31,1,2,4,8,8,8},{'8',14,17,17,14,17,17,14},
 {'9',14,17,17,15,1,2,12},
 {':',0,4,0,0,4,0,0},{'-',0,0,0,31,0,0,0},{'+',0,4,4,31,4,4,0},{'.',0,0,0,0,0,12,12},
 {'>',8,4,2,1,2,4,8},{'/',0,1,2,4,8,16,0}
};

static inline void text(uint32_t *cv, int x, int y, const char *s, int scale, uint32_t col)
{
    for (; *s; s++, x += 6 * scale) {
        char ch = *s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        for (unsigned g = 0; g < sizeof gfx_font / sizeof gfx_font[0]; g++) {
            if (gfx_font[g][0] != (uint8_t)ch) continue;
            for (int r = 0; r < 7; r++)
                for (int c = 0; c < 5; c++)
                    if (gfx_font[g][r + 1] & (16 >> c))
                        rect(cv, x + c * scale, y + r * scale, scale, scale, col);
            break;
        }
    }
}

static inline void number(uint32_t *cv, int x, int y, unsigned v, int scale, uint32_t col)
{
    char buf[11];
    int i = 10;
    buf[i] = 0;
    do { buf[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    text(cv, x, y, buf + i, scale, col);
}
