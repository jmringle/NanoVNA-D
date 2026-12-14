/* Matchet's drawing layer: portrait, 240 x 320, ports on top. Screens draw only through this, so the same
 * screen code runs on the NanoVNA (an LCD backend) and in the PC simulator (sim/sim.c). */
#ifndef MATCHET_GFX_H
#define MATCHET_GFX_H

#include <stdint.h>

#define SCREEN_W 240
#define SCREEN_H 320

typedef uint16_t color_t;  // RGB565, red in the top bits (firmware/lcd_map.h swaps the bytes for the LCD)
#define COLOR_RGB565(r, g, b) ((color_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define COLOR_BLACK    COLOR_RGB565(0, 0, 0)
#define COLOR_WHITE    COLOR_RGB565(255, 255, 255)
#define COLOR_SELECTED COLOR_RGB565(0, 90, 200)
#define COLOR_NOTICE   COLOR_RGB565(255, 200, 0)
#define COLOR_BUTTON   COLOR_RGB565(60, 60, 60)

// A 1-bit font (tools/font_from_ttf.py): `count` glyphs from character `first`, each `widths[i]` pixels
// wide and `height` rows of `stride` bytes, the leftmost pixel in bit 7 of a row's first byte.
typedef struct { uint8_t first, count, height, stride; const uint8_t *widths, *bits; } font_t;
extern const font_t font_body;
extern const font_t font_big;  // Atkinson Hyperlegible Bold 56 px, '.' to '>' only (digits): readouts

// The backend (sim/sim.c, or the LCD's): fill a rectangle, and hear about each text drawn (the simulator
// checks text for overlap; the LCD ignores it). Both clip to the screen.
void gfx_fill(int x, int y, int w, int h, color_t color);
void gfx_text_drawn(int x, int y, int w, int h, const char *text);

// Shared: text in a font, its top-left at x, y; returns its width. Characters the font lacks draw as '?'.
int gfx_text(int x, int y, const char *text, const font_t *font, color_t color);
int gfx_text_width(const char *text, const font_t *font);

#endif
