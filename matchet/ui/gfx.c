/* Matchet's drawing layer: text, drawn through the backend's gfx_fill (one run of lit pixels at a time). */
#include "gfx.h"

static unsigned glyph_index(const font_t *font, char c) {
  unsigned i = (unsigned char)c - font->first;
  return i < font->count ? i : (unsigned)('?' - font->first);
}

static int lit(const font_t *font, unsigned g, int row, int col) {
  return font->bits[(g * font->height + row) * font->stride + col / 8] & (0x80 >> (col % 8));
}

int gfx_text_width(const char *text, const font_t *font) {
  int w = 0;
  for (; *text; text++) w += font->widths[glyph_index(font, *text)];
  return w;
}

int gfx_text(int x, int y, const char *text, const font_t *font, color_t color) {
  int start = x;
  for (const char *c = text; *c; c++) {
    unsigned g = glyph_index(font, *c);
    int w = font->widths[g];
    for (int row = 0; row < font->height; row++) {
      for (int col = 0; col < w; col++) {
        if (!lit(font, g, row, col)) continue;
        int run = 1;
        while (col + run < w && lit(font, g, row, col + run)) run++;
        gfx_fill(x + col, y + row, run, 1, color);
        col += run - 1;
      }
    }
    x += w;
  }
  gfx_text_drawn(start, y, x - start, font->height, text);
  return x - start;
}
