/* Matchet's portrait screen on the NanoVNA-H's landscape LCD: rectangles turned a quarter turn in software
 * (lcd_fill stays as it is), touches turned back, and colors put in the byte order the LCD takes.
 * Pure arithmetic, tested on the PC (tests/test_lcd_map.c). */
#ifndef MATCHET_LCD_MAP_H
#define MATCHET_LCD_MAP_H

#include <stdbool.h>
#include <stdint.h>

#define PORTRAIT_W 240
#define PORTRAIT_H 320
#define LANDSCAPE_W 320
#define LANDSCAPE_H 240

typedef struct { int x, y, w, h; } lcd_rect_t;

// Portrait (x, y) is landscape (y, 239 - x): Matchet's top is the LCD's left edge.
// TODO(unit): confirm the ports end up on top; if not, turn the other way (landscape (319 - y, x)).
static inline bool lcd_map_rect(int x, int y, int w, int h, lcd_rect_t *out) {
  long x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
  long x1 = (long)x + w, y1 = (long)y + h;  // long: no overflow for any int sizes
  if (x1 > PORTRAIT_W) x1 = PORTRAIT_W;
  if (y1 > PORTRAIT_H) y1 = PORTRAIT_H;
  if (x0 >= x1 || y0 >= y1) return false;
  *out = (lcd_rect_t){.x = (int)y0, .y = (int)(PORTRAIT_W - x1), .w = (int)(y1 - y0), .h = (int)(x1 - x0)};
  return true;
}

// A touch at landscape pixel (lx, ly), already calibrated, as a portrait pixel.
static inline void lcd_map_touch(int lx, int ly, int *x, int *y) {
  *x = PORTRAIT_W - 1 - ly;
  *y = lx;
}

static inline uint16_t lcd_map_color(uint16_t rgb565) { return (uint16_t)((rgb565 >> 8) | (rgb565 << 8)); }

#endif
