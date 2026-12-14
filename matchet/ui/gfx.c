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

void gfx_line(int x0, int y0, int x1, int y1, color_t color) {
  if (y0 == y1) { gfx_fill(x0 < x1 ? x0 : x1, y0, (x1 > x0 ? x1 - x0 : x0 - x1) + 1, 1, color); return; }
  if (x0 == x1) { gfx_fill(x0, y0 < y1 ? y0 : y1, 1, (y1 > y0 ? y1 - y0 : y0 - y1) + 1, color); return; }
  // Bresenham: step along the longer axis, one pixel at a time.
  const int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
  const int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    gfx_fill(x0, y0, 1, 1, color);
    if (x0 == x1 && y0 == y1) return;
    const int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void gfx_line_each(int x0, int y0, int x1, int y1, void (*dot)(int x, int y)) {
  const int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
  const int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    dot(x0, y0);
    if (x0 == x1 && y0 == y1) return;
    const int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void gfx_circle(int cx, int cy, int r, color_t color) {
  // Midpoint circle: one eighth worked out, drawn eight ways.
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    const int px[8] = {x, y, -y, -x, -x, -y, y, x}, py[8] = {y, x, x, y, -y, -x, -x, -y};
    for (int i = 0; i < 8; i++) gfx_fill(cx + px[i], cy + py[i], 1, 1, color);
    y++;
    if (err < 0) err += 2 * y + 1;
    else { x--; err += 2 * (y - x) + 1; }
  }
}
