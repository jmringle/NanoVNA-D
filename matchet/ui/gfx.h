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
// A command line's look (user 2026-12-17): the selection neon green with black text on it (white on neon green
// is unreadable), the other buttons dark green with white text.
#define COLOR_SELECTED    COLOR_RGB565(57, 255, 20)
#define COLOR_ON_SELECTED COLOR_BLACK
#define COLOR_NOTICE   COLOR_RGB565(255, 200, 0)
#define COLOR_BUTTON   COLOR_RGB565(0, 72, 0)
#define COLOR_GRID     COLOR_RGB565(60, 60, 60)  // the charts' grid (it was the buttons' grey)
// Behind the SWR graph: dim, so the white trace and the grid stay clear on them.
#define COLOR_ZONE_GOOD COLOR_RGB565(0, 56, 0)    // under 1.5
#define COLOR_ZONE_OK   COLOR_RGB565(56, 48, 0)   // 1.5 to under 4 (tune.h swr_zone)
#define COLOR_ZONE_POOR COLOR_RGB565(64, 0, 0)    // 4 and over
// The same zones, bright: the best SWR's color says good, OK or poor at a glance.
#define COLOR_GOOD COLOR_RGB565(60, 220, 60)
#define COLOR_OK   COLOR_RGB565(255, 200, 0)
#define COLOR_POOR COLOR_RGB565(255, 80, 60)
#define COLOR_BAND COLOR_RGB565(34, 211, 238)     // the band's edges on the charts: cyan, as the app (user 2026-12-17)
// Matchet's icon (Radio repo, matchet/packaging/icon.svg, the M of 2026-12-19): its body and edge, the M's
// neon green trace and the cyan match dot.
#define COLOR_ICON_BODY  COLOR_RGB565(7, 11, 7)
#define COLOR_ICON_EDGE  COLOR_RGB565(29, 58, 26)
#define COLOR_ICON_TRACE COLOR_RGB565(57, 255, 20)
#define COLOR_ICON_DOT   COLOR_RGB565(34, 211, 238)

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
// Shared: a 1 px line, end points included, and a 1 px circle (charts). Always the same pixels for the same
// arguments, so drawing a line again in black erases exactly it.
void gfx_line(int x0, int y0, int x1, int y1, color_t color);
void gfx_circle(int cx, int cy, int r, color_t color);
// The same line's pixels, one at a time, for a caller that colors each itself (erasing onto a background).
void gfx_line_each(int x0, int y0, int x1, int y1, void (*dot)(int x, int y));

#endif
