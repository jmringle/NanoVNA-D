/* The PC simulator's backend for gfx.h. */
#include <stdio.h>
#include <string.h>
#include "sim.h"

#define MAX_TEXTS 64

static color_t screen[SCREEN_H][SCREEN_W];
static sim_text_t texts[MAX_TEXTS];
static unsigned text_count;
static bool too_many;  // more text than recorded: reported by sim_check

static unsigned long largest_fill, changes;
void sim_reset_painted(void) { largest_fill = changes = 0; }
unsigned long sim_changes(void) { return changes; }
unsigned long sim_largest_fill(void) { return largest_fill; }

void sim_clear(void) {
  sim_reset_painted();
  memset(screen, 0, sizeof screen);
  text_count = 0;
  too_many = false;
}

void sim_clear_texts(void) {
  text_count = 0;
  too_many = false;
}

color_t sim_pixel(int x, int y) {
  return (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) ? screen[y][x] : COLOR_BLACK;
}

const sim_text_t *sim_texts(void) { return texts; }
unsigned sim_text_count(void) { return text_count; }

void gfx_fill(int x, int y, int w, int h, color_t color) {
  if (w > 0 && h > 0 && (unsigned long)w * (unsigned long)h > largest_fill) largest_fill = (unsigned long)w * (unsigned long)h;
  for (int row = y < 0 ? 0 : y; row < y + h && row < SCREEN_H; row++)
    for (int col = x < 0 ? 0 : x; col < x + w && col < SCREEN_W; col++) {
      changes += screen[row][col] != color;
      screen[row][col] = color;
    }
}

void gfx_text_drawn(int x, int y, int w, int h, const char *text) {
  if (text_count == MAX_TEXTS) { too_many = true; return; }
  sim_text_t *t = &texts[text_count++];
  *t = (sim_text_t){x, y, w, h, ""};
  snprintf(t->text, sizeof t->text, "%s", text);
}

bool sim_check(char *why, size_t size) {
  snprintf(why, size, "ok");
  if (too_many) { snprintf(why, size, "more than %d texts on one screen", MAX_TEXTS); return false; }
  for (unsigned i = 0; i < text_count; i++) {
    const sim_text_t *a = &texts[i];
    if (a->x < 0 || a->y < 0 || a->x + a->w > SCREEN_W || a->y + a->h > SCREEN_H) {
      snprintf(why, size, "\"%s\" runs off the screen (%d,%d %dx%d)", a->text, a->x, a->y, a->w, a->h);
      return false;
    }
    for (unsigned j = i + 1; j < text_count; j++) {
      const sim_text_t *b = &texts[j];
      if (a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h) {
        snprintf(why, size, "\"%s\" and \"%s\" overlap", a->text, b->text);
        return false;
      }
    }
  }
  return true;
}

static void put32(FILE *f, uint32_t v) { for (int i = 0; i < 4; i++) fputc((v >> (8 * i)) & 0xFF, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 0xFF, f); fputc(v >> 8, f); }

bool sim_save_bmp(const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  const uint32_t row = SCREEN_W * 3, size = 54 + row * SCREEN_H;  // 240 * 3 is a multiple of 4: no padding
  fputs("BM", f); put32(f, size); put32(f, 0); put32(f, 54);
  put32(f, 40); put32(f, SCREEN_W); put32(f, (uint32_t)-SCREEN_H);  // negative height: top row first
  put16(f, 1); put16(f, 24); put32(f, 0); put32(f, row * SCREEN_H); put32(f, 2835); put32(f, 2835);
  put32(f, 0); put32(f, 0);
  for (int y = 0; y < SCREEN_H; y++)
    for (int x = 0; x < SCREEN_W; x++) {
      color_t c = screen[y][x];
      fputc((c << 3) & 0xF8, f); fputc((c >> 3) & 0xFC, f); fputc((c >> 8) & 0xF8, f);  // B, G, R
    }
  return fclose(f) == 0;
}
