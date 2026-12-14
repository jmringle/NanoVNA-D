/* Matchet's screens. */
#include "screens.h"
#include "gfx.h"
#include "../restricted.h"
#include "../tables.h"
#include "cal_ranges.h"

#define ROW_H 24  // the 21 px line plus room for the highlight
#define TITLE_H 28
#define LINE_H 22
#define BUTTON_Y (SCREEN_H - 40)
#define BUTTON_W 108
#define BUTTON_H 32
static const int button_x[2] = {8, 124};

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
  int x = button_x[which];
  gfx_fill(x, BUTTON_Y, BUTTON_W, BUTTON_H, focused ? COLOR_SELECTED : COLOR_BUTTON);
  gfx_text(x + (BUTTON_W - gfx_text_width(label, &font_body)) / 2, BUTTON_Y + (BUTTON_H - font_body.height) / 2,
           label, &font_body, COLOR_WHITE);
}

static int button_at(int x, int y, int count) {
  for (int i = 0; i < count; i++)
    if (x >= button_x[i] && x < button_x[i] + BUTTON_W && y >= BUTTON_Y && y < BUTTON_Y + BUTTON_H) return i;
  return -1;
}

// One preset: its name and sweep, the restricted-band notice if the sweep touches one, Back and Calibrate.
void draw_preset_detail(unsigned preset, unsigned focus, bool can_calibrate) {
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  char line[48];
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, p->name, &font_body, COLOR_WHITE);
  mhz_range(line, sizeof line, p->start, p->stop);
  gfx_text(4, 4 + 2 * LINE_H, line, &font_body, COLOR_WHITE);
  restricted_notice(4 + 4 * LINE_H, p->start, p->stop);
  button(0, "Back", focus == 0);
  if (can_calibrate) button(1, "Calibrate", focus == 1);
}

int preset_detail_button_at(int x, int y, bool can_calibrate) { return button_at(x, y, can_calibrate ? 2 : 1); }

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
