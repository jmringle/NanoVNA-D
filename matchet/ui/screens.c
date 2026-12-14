/* Matchet's screens. */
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

// Text built into a buffer without the C library's printf (it needs a heap the NanoVNA doesn't have).
// Each appends what fits and keeps the buffer ended; *p is where the next part goes.
static void put(char **p, char *end, const char *s) {
  while (*s && *p < end - 1) *(*p)++ = *s++;
  **p = 0;
}

static void put_uint(char **p, char *end, uint32_t v, int digits) {  // at least `digits` digits
  char tmp[11];
  int n = 0;
  do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v || n < digits);
  while (n && *p < end - 1) *(*p)++ = tmp[--n];
  **p = 0;
}

void format_mhz(char *out, size_t size, uint32_t hz) {
  char *p = out, *end = out + size;
  uint32_t part = hz % 1000000;
  int digits = 6;
  put_uint(&p, end, hz / 1000000, 1);
  if (!part) return;
  while (part % 10 == 0) { part /= 10; digits--; }
  put(&p, end, ".");
  put_uint(&p, end, part, digits);
}

// "low-high MHz"
static void mhz_range(char *out, size_t size, uint32_t low, uint32_t high) {
  char *p = out, *end = out + size, part[16];
  format_mhz(part, sizeof part, low);
  put(&p, end, part);
  put(&p, end, "-");
  format_mhz(part, sizeof part, high);
  put(&p, end, part);
  put(&p, end, " MHz");
}

// One preset: its name and sweep, the restricted-band notice if the sweep touches one, and Back.
void draw_preset_detail(unsigned preset) {
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  char line[48];
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, p->name, &font_body, COLOR_WHITE);
  mhz_range(line, sizeof line, p->start, p->stop);
  gfx_text(4, 4 + 2 * LINE_H, line, &font_body, COLOR_WHITE);
  uint32_t r_low, r_high;
  if (restricted_overlap(p->start, p->stop, &r_low, &r_high)) {  // a notice, never a refusal
    mhz_range(line, sizeof line, r_low, r_high);  // its own line: 156.52475-156.52525 is long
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

// One line of text from outside (the msg USB command), cut with "..." to fit between the margins.
static void text_fitted(int y, const char *text, color_t color) {
  char line[96];  // more than fit: the narrowest glyph is 3 px
  const int room = SCREEN_W - 8;
  size_t n = 0;
  while (text[n] && n < sizeof line - 1) { line[n] = text[n]; n++; }
  line[n] = 0;
  if (text[n] || gfx_text_width(line, &font_body) > room) {
    const int dots = gfx_text_width("...", &font_body);
    while (n > 0 && (line[n] = 0, gfx_text_width(line, &font_body) + dots > room)) n--;
    char *p = line + n;
    put(&p, line + sizeof line, "...");
  }
  gfx_text(4, y, line, &font_body, color);
}

void draw_message(const char *header, const char *text) {
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  if (header) text_fitted(4, header, COLOR_WHITE);
  if (text) text_fitted(4 + 2 * LINE_H, text, COLOR_WHITE);
}

void draw_dfu(void) {
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, "Firmware update mode", &font_body, COLOR_WHITE);
  gfx_text(4, 4 + 2 * LINE_H, "Power off and on to leave", &font_body, COLOR_WHITE);
}
