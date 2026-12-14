/* Matchet's drawing layer: text, drawn through the backend's gfx_fill (one run of lit pixels at a time). */
#include "gfx.h"

static const uint8_t *glyph(const font_t *font, char c) {
  unsigned i = (unsigned char)c - font->first;
  if (i >= font->count) i = '?' - font->first;
  return &font->bits[i * font->height];
}

static int glyph_width(const uint8_t *g) { return 8 - (g[0] & 7); }

int gfx_text_width(const char *text, const font_t *font) {
  int w = 0;
  for (; *text; text++) w += glyph_width(glyph(font, *text));
  return w;
}

int gfx_text(int x, int y, const char *text, const font_t *font, color_t color) {
  int start = x;
  for (const char *c = text; *c; c++) {
    const uint8_t *g = glyph(font, *c);
    int w = glyph_width(g);
    for (int row = 0; row < font->height; row++) {
      uint8_t bits = row == 0 ? g[0] & 0xF8 : g[row];
      for (int col = 0; col < w; col++) {
        if (!(bits & (0x80 >> col))) continue;
        int run = 1;
        while (col + run < w && (bits & (0x80 >> (col + run)))) run++;
        gfx_fill(x + col, y + row, run, 1, color);
        col += run - 1;
      }
    }
    x += w;
  }
  gfx_text_drawn(start, y, x - start, font->height, text);
  return x - start;
}
