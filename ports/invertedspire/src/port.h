/* What the handheld layer shares between its files. */
#ifndef PORT_H
#define PORT_H
#include <stdint.h>
#include <stdbool.h>

#define OUT_W 320           /* shown doubled on the 640x480 screens */
#define OUT_H 240

/* the book of flasks, map, alchemy and wonders, opened over the game */
typedef struct { bool open; int cursor[4]; } Book;
extern Book book;

bool render_init(const char *art_path);
void render_frame(uint32_t *fb);            /* OUT_W x OUT_H, 0xAARRGGBB */

bool audio_init(void);
/* how much of each layer should be heard (0..256), and how far under water the listener is */
void audio_music(int tune, int bed, int band, int danger, int muffle);
#endif
