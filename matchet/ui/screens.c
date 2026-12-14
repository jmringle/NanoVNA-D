/* Matchet's screens. */
#include <string.h>
#include "screens.h"
#include "gfx.h"
#include "../restricted.h"
#include "../tables.h"
#include "cal_ranges.h"
#include "tune.h"

#define ROW_H 24  // the 21 px line plus room for the highlight
#define TITLE_H 28
#define LINE_H 22
#define BUTTON_H 32
// Buttons: 0 and 1 along the bottom, 2 the width of both, just above them.
static const struct { int x, y, w; } buttons[3] = {
  {8, SCREEN_H - 40, 108}, {124, SCREEN_H - 40, 108}, {8, SCREEN_H - 80, 224},
};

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

// The restricted-band notice for start..stop, three lines from y, if the range touches one (a notice,
// never a refusal).
static void restricted_notice(int y, uint32_t start, uint32_t stop) {
  uint32_t low, high;
  if (!restricted_overlap(start, stop, &low, &high)) return;
  char line[48];
  mhz_range(line, sizeof line, low, high);  // its own line: 156.52475-156.52525 is long
  gfx_text(4, y, "Restricted band", &font_body, COLOR_NOTICE);
  gfx_text(4, y + LINE_H, line, &font_body, COLOR_NOTICE);
  gfx_text(4, y + 2 * LINE_H, "47 CFR 15.205(a): keep it brief", &font_body, COLOR_NOTICE);
}

static void button(int which, const char *label, bool focused) {
  int x = buttons[which].x, y = buttons[which].y, w = buttons[which].w;
  gfx_fill(x, y, w, BUTTON_H, focused ? COLOR_SELECTED : COLOR_BUTTON);
  gfx_text(x + (w - gfx_text_width(label, &font_body)) / 2, y + (BUTTON_H - font_body.height) / 2,
           label, &font_body, COLOR_WHITE);
}

static bool on_button(int which, int x, int y) {
  return x >= buttons[which].x && x < buttons[which].x + buttons[which].w &&
         y >= buttons[which].y && y < buttons[which].y + BUTTON_H;
}

static int button_at(int x, int y, int count) {
  for (int i = 0; i < count; i++)
    if (on_button(i, x, y)) return i;
  return -1;
}

// One preset: its name and sweep, the restricted-band notice if the sweep touches one, and its buttons.
void draw_preset_detail(unsigned preset, unsigned focus, bool can_tune, bool can_calibrate) {
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  char line[48];
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, p->name, &font_body, COLOR_WHITE);
  mhz_range(line, sizeof line, p->start, p->stop);
  gfx_text(4, 4 + 2 * LINE_H, line, &font_body, COLOR_WHITE);
  restricted_notice(4 + 4 * LINE_H, p->start, p->stop);
  button(0, "Back", focus == BUTTON_BACK);
  if (can_tune) button(1, "Tune", focus == BUTTON_TUNE);
  if (can_calibrate) button(2, "Calibrate", focus == BUTTON_CALIBRATE);
}

int preset_detail_button_at(int x, int y, bool can_tune, bool can_calibrate) {
  if (on_button(0, x, y)) return BUTTON_BACK;
  if (can_tune && on_button(1, x, y)) return BUTTON_TUNE;
  if (can_calibrate && on_button(2, x, y)) return BUTTON_CALIBRATE;
  return -1;
}

// A range's name as shown: "HF", or "40m only" for the one-band slot.
static void range_label(char *out, size_t size, unsigned range, unsigned preset) {
  char *p = out, *end = out + size;
  put(&p, end, cal_range(range, preset).name);
  if (range == CAL_RANGE_ONE_BAND) put(&p, end, " only");
}

// The calibration ranges, then Cancel; under them the focused range's frequencies and any notice.
void draw_cal_range(unsigned preset, unsigned focus) {
  char line[48];
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, "Calibrate", &font_body, COLOR_WHITE);
  for (unsigned i = 0; i <= CAL_RANGE_COUNT; i++) {
    int y = TITLE_H + (int)i * ROW_H;
    if (i == focus) gfx_fill(0, y, SCREEN_W, ROW_H, COLOR_SELECTED);
    if (i < CAL_RANGE_COUNT) range_label(line, sizeof line, i, preset);
    gfx_text(8, y + (ROW_H - font_body.height) / 2, i < CAL_RANGE_COUNT ? line : "Cancel", &font_body, COLOR_WHITE);
  }
  if (focus >= CAL_RANGE_COUNT) return;
  cal_range_t r = cal_range(focus, preset);
  int y = TITLE_H + (CAL_RANGE_COUNT + 1) * ROW_H + 8;
  mhz_range(line, sizeof line, r.start, r.stop);
  gfx_text(4, y, line, &font_body, COLOR_WHITE);
  restricted_notice(y + LINE_H + 4, r.start, r.stop);
}

int cal_range_row_at(int x, int y) {
  if (x < 0 || x >= SCREEN_W || y < TITLE_H) return -1;
  int row = (y - TITLE_H) / ROW_H;
  return row <= CAL_RANGE_COUNT ? row : -1;
}

// An arrow up to the port, its shaft centered on x (the port's place on the case is checked on the unit).
static void arrow_up(int x, int top) {
  for (int i = 0; i < 12; i++) gfx_fill(x - i, top + i, 2 * i + 1, 1, COLOR_WHITE);
  gfx_fill(x - 3, top + 12, 7, 24, COLOR_WHITE);
}

static const char *const standard_names[] = {"OPEN", "SHORT", "LOAD"};

// One step: which part goes on PORT 1, and what the last try read like if it wasn't taken.
void draw_cal_step(unsigned range, unsigned preset, standard_t standard, cal_verdict_t verdict, unsigned focus) {
  char line[48], *p = line, *end = line + sizeof line;
  const unsigned s = standard <= STANDARD_LOAD ? standard : STANDARD_OPEN;
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  range_label(line, sizeof line, range, preset);
  gfx_text(4, 4, line, &font_body, COLOR_WHITE);
  p = line;
  put(&p, end, "Step ");
  put_uint(&p, end, s + 1, 1);
  put(&p, end, " of 3");
  gfx_text(4, 4 + LINE_H, line, &font_body, COLOR_WHITE);
  arrow_up(SCREEN_W / 2, 58);
  const char *port = "PORT 1 (CH0)";
  gfx_text((SCREEN_W - gfx_text_width(port, &font_body)) / 2, 98, port, &font_body, COLOR_WHITE);
  p = line;
  put(&p, end, "Attach the ");
  put(&p, end, standard_names[s]);
  gfx_text(4, 140, line, &font_body, COLOR_WHITE);
  gfx_text(4, 140 + LINE_H, "then press Measure", &font_body, COLOR_WHITE);
  const char *first = NULL, *second = "Check the part, try again";
  switch (verdict) {
    case READS_LIKE_OPEN:  first = "That reads like an OPEN"; second = "(or nothing attached)"; break;
    case READS_LIKE_SHORT: first = "That reads like a SHORT"; break;
    case READS_LIKE_LOAD:  first = "That reads like a LOAD"; break;
    case MEASURE_FAILED:   first = "Measuring didn't finish"; second = "Press Measure to try again"; break;
    case MEASURED:         break;
  }
  if (first) {
    gfx_text(4, 196, first, &font_body, COLOR_NOTICE);
    gfx_text(4, 196 + LINE_H, second, &font_body, COLOR_NOTICE);
  }
  button(0, "Measure", focus == 0);
  button(1, "Cancel", focus == 1);
}

int cal_step_button_at(int x, int y) { return button_at(x, y, 2); }

void draw_cal_done(unsigned range, unsigned preset, bool saved) {
  char line[48], *p = line, *end = line + sizeof line;
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  if (saved) {
    put(&p, end, "Saved: ");
    range_label(p, (size_t)(end - p), range, preset);
    gfx_text(4, 4, line, &font_body, COLOR_WHITE);
    cal_range_t r = cal_range(range, preset);
    mhz_range(line, sizeof line, r.start, r.stop);
    gfx_text(4, 4 + LINE_H, line, &font_body, COLOR_WHITE);
    p = line;
    put(&p, end, "In slot ");
    put_uint(&p, end, range + 1, 1);
    gfx_text(4, 4 + 2 * LINE_H, line, &font_body, COLOR_WHITE);
  } else {
    gfx_text(4, 4, "Not saved", &font_body, COLOR_NOTICE);
    gfx_text(4, 4 + LINE_H, "The calibration before", &font_body, COLOR_WHITE);
    gfx_text(4, 4 + 2 * LINE_H, "is back in use", &font_body, COLOR_WHITE);
  }
  button(0, "OK", true);
}

bool cal_done_button_at(int x, int y) { return button_at(x, y, 1) == 0; }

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

// Tune Mode: the lowest SWR big, where it is and which way to trim, then the SWR under the cursor.
// Slots: 0 title, 1 restricted notice, 2 "Lowest SWR", 3 the big value (or a status), 4-5 where and which way
// (or a hint), 6 the cursor.
static void set_slot(tune_view_t *v, int i, int x, int y, const char *text, const font_t *font, color_t color) {
  char *q = v->slot[i].text;
  put(&q, v->slot[i].text + sizeof v->slot[i].text, text);
  v->slot[i].x = x;
  v->slot[i].y = y;
  v->slot[i].font = font;
  v->slot[i].color = color;
}

void tune_view(unsigned preset, const tune_t *tune, tune_view_t *v) {
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  char line[48], value[8], *q = line, *end = line + sizeof line;
  for (int i = 0; i < TUNE_SLOTS; i++) set_slot(v, i, 4, 0, "", &font_body, COLOR_WHITE);
  put(&q, end, p->name);
  put(&q, end, ": Tune");
  set_slot(v, 0, 4, 4, line, &font_body, COLOR_WHITE);
  uint32_t low, high;
  if (restricted_overlap(p->start, p->stop, &low, &high))
    set_slot(v, 1, 4, 4 + LINE_H, "Restricted band: keep it brief", &font_body, COLOR_NOTICE);
  dip_t dip = tune_dip(tune->swr, tune->count);
  if (tune->count < 2) { set_slot(v, 3, 4, 76, "Sweeping...", &font_body, COLOR_WHITE); return; }
  if (!dip.found) { set_slot(v, 3, 4, 76, "No reading", &font_body, COLOR_NOTICE); return; }
  set_slot(v, 2, 4, 52, "Lowest SWR", &font_body, COLOR_WHITE);
  format_swr(value, sizeof value, dip.swr);
  set_slot(v, 3, (SCREEN_W - gfx_text_width(value, &font_big)) / 2, 76, value, &font_big, COLOR_WHITE);
  if (dip.swr >= 9.995f) {  // off the scale everywhere: there's no dip to name or trim to
    set_slot(v, 4, 4, 128, "SWR above 10", &font_body, COLOR_NOTICE);
    set_slot(v, 5, 4, 128 + LINE_H, "Is the antenna attached?", &font_body, COLOR_NOTICE);
    return;
  }
  const uint32_t hz = tune_hz(p->start, p->stop, tune->count, dip.index);
  q = line;
  put(&q, end, "at ");
  format_mhz(q, (size_t)(end - q), hz);
  q += strlen(q);
  put(&q, end, " MHz");
  set_slot(v, 4, 4, 128, line, &font_body, COLOR_WHITE);
  static const char *const sides[] = {"Below the band: shorten", "In the band", "Above the band: lengthen"};
  dip_side_t side = tune_side(hz, p->low, p->high);
  set_slot(v, 5, 4, 128 + LINE_H, sides[side], &font_body, side == DIP_IN ? COLOR_WHITE : COLOR_NOTICE);
  const unsigned c = tune->cursor < tune->count ? tune->cursor : 0;
  q = line;
  format_mhz(q, (size_t)(end - q), tune_hz(p->start, p->stop, tune->count, c));
  q += strlen(q);
  put(&q, end, " MHz: ");
  if (format_swr(value, sizeof value, tune->swr[c])) { put(&q, end, "SWR "); put(&q, end, value); }
  else put(&q, end, "no reading");
  set_slot(v, 6, 4, 212, line, &font_body, COLOR_WHITE);
}

static bool same_slot(const tune_slot_t *a, const tune_slot_t *b) {
  return a->x == b->x && a->y == b->y && a->font == b->font && a->color == b->color && strcmp(a->text, b->text) == 0;
}

void draw_tune_view(const tune_view_t *before, const tune_view_t *now) {
  if (!before) {
    gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
    button(0, "Back", true);
  }
  for (int i = 0; i < TUNE_SLOTS; i++) {
    const tune_slot_t *n = &now->slot[i];
    if (before) {
      const tune_slot_t *b = &before->slot[i];
      if (same_slot(b, n)) continue;
      if (b->text[0]) gfx_fill(0, b->y, SCREEN_W, b->font->height, COLOR_BLACK);  // the old line's strip
    }
    if (n->text[0]) {
      if (before) gfx_fill(0, n->y, SCREEN_W, n->font->height, COLOR_BLACK);
      gfx_text(n->x, n->y, n->text, n->font, n->color);
    }
  }
}

void draw_tune(unsigned preset, const tune_t *tune) {
  static tune_view_t v;  // static: the NanoVNA's sweep thread has a small stack
  tune_view(preset, tune, &v);
  draw_tune_view(NULL, &v);
}

bool tune_back_at(int x, int y) { return on_button(0, x, y); }
