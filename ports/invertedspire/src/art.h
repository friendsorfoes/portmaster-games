/* the lettering */
#ifndef ART_H
#define ART_H
#include <stdint.h>
typedef struct { int off, w, adv; } Glyph;
typedef struct { int h; const Glyph *glyphs; const uint8_t *pix; } Font;
extern const Font font_pixel;
#endif
