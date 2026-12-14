/* Matchet's screens. */
#include <stdio.h>
#include "screens.h"
#include "gfx.h"
#include "../restricted.h"
#include "../tables.h"

#define ROW_H 24  // the 21 px line plus room for the highlight
#define TITLE_H 28
#define LINE_H 22
#define BACK_X 8
#define BACK_Y (SCREEN_H - 40)
#define BACK_W 80
#define BACK_H 32

static unsigned list_rows(void) { return (SCREEN_H - TITLE_H) / ROW_H; }

// The first preset shown: the list scrolls just enough to keep the selected one on screen.
static unsigned list_top(unsigned selected) {
  return selected < list_rows() ? 0 : selected - list_rows() + 1;
}

// The preset list: a title, then one row per preset.
void draw_preset_list(const preset_list_t *list) {
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, "Presets", &font_body, COLOR_WHITE);
  const unsigned selected = list->selected < PRESET_COUNT ? list->selected : 0;
  const unsigned top = list_top(selected);
  for (unsigned i = top; i < PRESET_COUNT && i < top + list_rows(); i++) {
    int y = TITLE_H + (int)(i - top) * ROW_H;
    if (i == selected) gfx_fill(0, y, SCREEN_W, ROW_H, COLOR_SELECTED);
    gfx_text(8, y + (ROW_H - font_body.height) / 2, presets[i].name, &font_body, COLOR_WHITE);
  }
}

int preset_list_row_at(unsigned selected, int x, int y) {
  if (x < 0 || x >= SCREEN_W || y < TITLE_H || y >= SCREEN_H) return -1;
  unsigned i = list_top(selected < PRESET_COUNT ? selected : 0) + (unsigned)(y - TITLE_H) / ROW_H;
  return i < PRESET_COUNT && (unsigned)(y - TITLE_H) / ROW_H < list_rows() ? (int)i : -1;
}

// Hz as MHz, without trailing zeros: 6785500 is "6.7855", 108000000 is "108".
static void mhz(char *out, size_t size, uint32_t hz) {
  unsigned long whole = hz / 1000000, part = hz % 1000000;
  if (!part) { snprintf(out, size, "%lu", whole); return; }
  char digits[8];
  snprintf(digits, sizeof digits, "%06lu", part);
  for (int i = 5; i > 0 && digits[i] == '0'; i--) digits[i] = '\0';
  snprintf(out, size, "%lu.%s", whole, digits);
}

// One preset: its name and sweep, the restricted-band notice if the sweep touches one, and Back.
void draw_preset_detail(unsigned preset) {
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  char line[48], low[16], high[16];
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, p->name, &font_body, COLOR_WHITE);
  mhz(low, sizeof low, p->start);
  mhz(high, sizeof high, p->stop);
  snprintf(line, sizeof line, "%s-%s MHz", low, high);
  gfx_text(4, 4 + 2 * LINE_H, line, &font_body, COLOR_WHITE);
  uint32_t r_low, r_high;
  if (restricted_overlap(p->start, p->stop, &r_low, &r_high)) {  // a notice, never a refusal
    mhz(low, sizeof low, r_low);
    mhz(high, sizeof high, r_high);
    snprintf(line, sizeof line, "%s-%s MHz", low, high);  // its own line: 156.52475-156.52525 is long
    gfx_text(4, 4 + 4 * LINE_H, "Restricted band", &font_body, COLOR_NOTICE);
    gfx_text(4, 4 + 5 * LINE_H, line, &font_body, COLOR_NOTICE);
    gfx_text(4, 4 + 6 * LINE_H, "47 CFR 15.205(a): keep it brief", &font_body, COLOR_NOTICE);
  }
  gfx_fill(BACK_X, BACK_Y, BACK_W, BACK_H, COLOR_SELECTED);  // Back has the focus: press returns
  const char *back = "Back";
  gfx_text(BACK_X + (BACK_W - gfx_text_width(back, &font_body)) / 2, BACK_Y + (BACK_H - font_body.height) / 2,
           back, &font_body, COLOR_WHITE);
}

bool preset_detail_back_at(int x, int y) {
  return x >= BACK_X && x < BACK_X + BACK_W && y >= BACK_Y && y < BACK_Y + BACK_H;
}
