/* Matchet's screens. */
#include <limits.h>
#include <string.h>
#include "screens.h"
#include "text.h"
#include "gfx.h"
#include "../restricted.h"
#include "../tables.h"
#include "cal_ranges.h"
#include "tune.h"
#include "check.h"
#include "port2.h"
#include "transformer.h"
#include "cable.h"
#include "sweep.h"

// Text on the selection is black whatever its usual color: neon green under white, or under green, can't be read.
static color_t ink(bool selected, color_t usual) { return selected ? COLOR_ON_SELECTED : usual; }

#define ROW_H 24  // the 21 px line plus room for the highlight
#define TITLE_H 28
#define LINE_H 22
#define BUTTON_H 32
// Buttons: 0 and 1 along the bottom, 2 the width of both just above them, or 3 and 4 there side by side;
// 5, 6 and 7 three along the bottom (Charts over any range, the wizard's THRU step); 8 the full width above 3
// and 4 (a preset's Calibrate); 8 to 11 four along the bottom (a band's Chart: Back, the switch, the type,
// Field; "Vertical", the widest label, is 52 px).
static const struct { int x, y, w; } buttons[12] = {
  {8, SCREEN_H - 40, 108}, {124, SCREEN_H - 40, 108}, {8, SCREEN_H - 80, 224},
  {8, SCREEN_H - 80, 108}, {124, SCREEN_H - 80, 108},
  {4, SCREEN_H - 40, 74}, {83, SCREEN_H - 40, 74}, {162, SCREEN_H - 40, 74},
  {4, SCREEN_H - 40, 55}, {63, SCREEN_H - 40, 55}, {122, SCREEN_H - 40, 55}, {181, SCREEN_H - 40, 55},
};

// Redrawing the same screen (screens_keep): each part (a title, a row, a button, a block of notes) has a
// fingerprint of what it shows; only a part whose fingerprint changed is painted, over its own background,
// so nothing goes black between one frame and the next. Drawing whole records the fingerprints.
static bool keep;
void screens_keep(bool on) { keep = on; }
#define PARTS 18
static uint32_t part_sig[PARTS];
static uint32_t sig_text(uint32_t h, const char *s) {  // FNV-1a, the text and its end
  while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
  return h * 16777619u;
}
static uint32_t sig_num(uint32_t h, uint32_t v) {
  for (int i = 0; i < 4; i++, v >>= 8) h = (h ^ (v & 0xff)) * 16777619u;
  return h;
}
#define SIG_START 2166136261u
static bool part_changed(unsigned i, uint32_t sig) {
  const bool changed = !keep || part_sig[i] != sig;
  part_sig[i] = sig;
  return changed;
}
static void clear_screen(void) { if (!keep) gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK); }
// A part that's a block of the screen from y to y + h: true if it's to be drawn (cleared first when kept).
static bool block_changed(unsigned part, uint32_t sig, int y, int h) {
  if (!part_changed(part, sig)) return false;
  if (keep) gfx_fill(0, y, SCREEN_W, h, COLOR_BLACK);
  return true;
}
// A screen's title, part 0.
static void title(const char *text) {
  if (!part_changed(0, sig_text(SIG_START, text))) return;
  if (keep) gfx_fill(0, 0, SCREEN_W, TITLE_H, COLOR_BLACK);
  gfx_text(4, 4, text, &font_body, COLOR_WHITE);
}

static unsigned list_rows(void) { return (SCREEN_H - TITLE_H) / ROW_H; }

// The list's rows: Back, then the presets. Scrolled, the first row on screen is "More above"; with more below,
// the last is "More below" (user 2026-12-19: touch pages the list, as tapping a row opens it). `content`: the
// rows of the list shown between them, from `top`.
#define LIST_ALL (PRESET_COUNT + 1)
static void list_layout(unsigned top, bool *up, bool *down, unsigned *content) {
  *up = top > 0;
  const unsigned avail = list_rows() - *up;
  *down = top + avail < LIST_ALL;
  *content = avail - *down;
}
// The most a page can scroll: the last row at the bottom, under More above.
static unsigned list_max_top(void) { return LIST_ALL > list_rows() ? LIST_ALL - (list_rows() - 1) : 0; }

unsigned preset_list_fit(unsigned top, unsigned lit) {
  if (top > list_max_top()) top = list_max_top();
  if (lit < top) top = lit;
  for (;;) {
    bool up, down;
    unsigned content;
    list_layout(top, &up, &down, &content);
    if (lit < top + content || top >= list_max_top()) return top;
    top++;
  }
}

unsigned preset_list_page(unsigned top, bool down, unsigned *lit) {
  const unsigned page = list_rows() - 2;  // the rows between the two More rows
  top = down ? top + page : top > page ? top - page : 0;
  if (top > list_max_top()) top = list_max_top();
  *lit = top ? top : 1;  // the first preset shown (never Back: the jog carries on down the presets)
  return preset_list_fit(top, *lit);
}

static unsigned highlighted_row(const preset_list_t *list) {
  return list->back ? 0 : (list->selected < PRESET_COUNT ? list->selected : 0) + 1;
}

// A small triangle, 9 px wide and 5 tall, pointing up or down, its top left at x, y.
static void arrow(int x, int y, bool down) {
  for (int i = 0; i < 5; i++) gfx_fill(x + i, y + (down ? i : 4 - i), 9 - 2 * i, 1, COLOR_WHITE);
}

// What's on screen row `shown` (0 under the title): a list row, or PRESET_LIST_ABOVE or _BELOW.
static int list_slot(unsigned top, unsigned shown) {
  bool up, down;
  unsigned content;
  list_layout(top, &up, &down, &content);
  if (up && shown == 0) return PRESET_LIST_ABOVE;
  if (down && shown == list_rows() - 1) return PRESET_LIST_BELOW;
  const unsigned r = top + shown - up;
  return r < LIST_ALL ? (int)r : -1;
}

// The preset list: a title, the Back row, then one row per preset, with More above and More below rows (an
// arrow and the words) to page it by touch.
void draw_preset_list(const preset_list_t *list) {
  clear_screen();
  title("Presets");
  const unsigned lit = highlighted_row(list), top = preset_list_fit(list->top, lit);
  for (unsigned shown = 0; shown < list_rows() && 1 + shown < PARTS; shown++) {  // parts 1 ...: the rows on screen
    const int r = list_slot(top, shown);
    const bool more = r == PRESET_LIST_ABOVE || r == PRESET_LIST_BELOW;
    const char *name = more ? (r == PRESET_LIST_ABOVE ? "More above" : "More below")
                            : r < 0 ? "" : r ? presets[r - 1].name : "Back";
    const bool is_lit = r >= 0 && (unsigned)r == lit;
    if (!part_changed(1 + shown, sig_num(sig_text(SIG_START, name), is_lit))) continue;
    const int y = TITLE_H + (int)shown * ROW_H, ty = y + (ROW_H - font_body.height) / 2;
    gfx_fill(0, y, SCREEN_W, ROW_H, is_lit ? COLOR_SELECTED : COLOR_BLACK);
    if (more) {
      arrow(8, y + (ROW_H - 5) / 2, r == PRESET_LIST_BELOW);
      gfx_text(24, ty, name, &font_body, COLOR_BAND);
      continue;
    }
    gfx_text(8, ty, name, &font_body, ink(is_lit, r ? COLOR_WHITE : COLOR_BAND));
  }
}

int preset_list_row_at(const preset_list_t *list, int x, int y) {
  if (x < 0 || x >= SCREEN_W || y < TITLE_H || y >= SCREEN_H) return -1;
  const unsigned shown = (unsigned)(y - TITLE_H) / ROW_H;
  if (shown >= list_rows()) return -1;
  return list_slot(preset_list_fit(list->top, highlighted_row(list)), shown);
}

// Home and the check menu: full-width buttons down the screen.
#define MENU_TOP 40
// Up to four buttons are tall; Home's six or seven are shorter, so all of them fit without scrolling.
static int menu_h(unsigned count) { return count > 6 ? 32 : count > 4 ? 38 : 48; }
static int menu_step(unsigned count) { return count > 6 ? 38 : count > 4 ? 46 : 58; }

void draw_menu(const char *heading, const char *const *labels, unsigned count, unsigned focus) {
  clear_screen();
  title(heading);
  for (unsigned i = 0; i < count && 1 + i < PARTS; i++) {  // parts 1 ...: the buttons
    if (!part_changed(1 + i, sig_num(sig_num(sig_text(SIG_START, labels[i]), i == focus), count))) continue;
    const int y = MENU_TOP + (int)i * menu_step(count);
    gfx_fill(8, y, SCREEN_W - 16, menu_h(count), i == focus ? COLOR_SELECTED : COLOR_BUTTON);
    gfx_text((SCREEN_W - gfx_text_width(labels[i], &font_body)) / 2, y + (menu_h(count) - font_body.height) / 2,
             labels[i], &font_body, ink(i == focus, COLOR_WHITE));
  }
}

void draw_dfu_ask(unsigned focus) {
  static const char *const labels[] = {"Back", "Enter"};
  static const char *const lines[] = {"Firmware update mode:", "the NanoVNA waits for", "the Matchet app's",
                                      "Firmware tab. Power", "off and on to leave."};
  draw_menu("Firmware update", labels, 2, focus);
  if (!block_changed(PARTS - 1, SIG_START, 160, 5 * LINE_H)) return;
  for (int i = 0; i < 5; i++) gfx_text(8, 160 + i * LINE_H, lines[i], &font_body, COLOR_WHITE);
}

int menu_button_at(unsigned count, int x, int y) {
  if (x < 8 || x >= SCREEN_W - 8 || y < MENU_TOP) return -1;
  const unsigned i = (unsigned)(y - MENU_TOP) / (unsigned)menu_step(count);
  return i < count && (y - MENU_TOP) % menu_step(count) < menu_h(count) ? (int)i : -1;
}

// Home's battery, at the right of the title line: NanoVNA-D's levels (plot.c): empty at 3.2 V, full at 4.1 V
// in 9 steps, the warning under 3.3 V. Part PARTS - 1 (Home's buttons are 1-6).
#define BATTERY_BOTTOM_MV 3200
#define BATTERY_TOP_MV 4100
#define BATTERY_WARNING_MV 3300
int battery_tenths(int16_t mv) { return mv <= 0 ? -1 : (mv + 50) / 100; }
// A rough percent (user 2026-12-16): where the voltage sits on NanoVNA-D's icon scale (plot.c, 3.2-4.1 V),
// to the nearest 25%. Voltage can't place a lithium cell's middle charge accurately (flat curve, and it's
// read under load: Battery University BU-903), so no finer step than it can back. -1: no reading.
int battery_percent(int16_t mv) {
  if (mv <= 0) return -1;
  const int span = BATTERY_TOP_MV - BATTERY_BOTTOM_MV;
  const int c = mv < BATTERY_BOTTOM_MV ? BATTERY_BOTTOM_MV : mv > BATTERY_TOP_MV ? BATTERY_TOP_MV : mv;
  return ((c - BATTERY_BOTTOM_MV) * 8 + span) / (2 * span) * 25;  // round(4 x fraction) x 25
}
static uint32_t battery_sig(int16_t mv) { return sig_num(sig_num(SIG_START, (uint32_t)battery_percent(mv)), mv > 0 && mv < BATTERY_WARNING_MV); }
bool battery_looks_same(int16_t a, int16_t b) { return battery_sig(a) == battery_sig(b); }

static void put_tenths(char **p, char *end, uint32_t tenths, int places);
void draw_battery(int16_t mv) {
  const int y = 4, h = 13, icon_w = 22;
  if (!part_changed(PARTS - 1, battery_sig(mv))) return;
  if (keep) gfx_fill(BATTERY_LEFT, 0, SCREEN_W - BATTERY_LEFT, TITLE_H, COLOR_BLACK);
  const int tenths = battery_tenths(mv);
  if (tenths < 0) return;  // can't be measured on this unit: nothing, no guess
  char text[12], *p = text, *end = text + sizeof text;
  put_uint(&p, end, (uint32_t)battery_percent(mv), 1);
  put(&p, end, "%");
  const color_t color = mv < BATTERY_WARNING_MV ? COLOR_POOR : COLOR_WHITE;
  const int tw = gfx_text_width(text, &font_body), tx = SCREEN_W - 4 - tw, ix = tx - 8 - icon_w - 3, iy = y + 4;
  gfx_text(tx, y, text, &font_body, color);
  gfx_fill(ix, iy, icon_w, 2, color);                // the outline
  gfx_fill(ix, iy + h - 2, icon_w, 2, color);
  gfx_fill(ix, iy, 2, h, color);
  gfx_fill(ix + icon_w - 2, iy, 2, h, color);
  gfx_fill(ix + icon_w, iy + 4, 3, h - 8, color);    // the terminal
  int level = (tenths * 100 - BATTERY_BOTTOM_MV) / 100;  // 0 to 9
  if (level < 0) level = 0;
  if (level > 9) level = 9;
  if (level) gfx_fill(ix + 3, iy + 3, 2 * level, h - 6, color);  // 18 px inside, 2 a step
}

// The power-on screen: icon.svg drawn from its shapes, scaled 160/824 (its body is 824 px from 100).
#define SPLASH_SIZE 160
#define SPLASH_X ((SCREEN_W - SPLASH_SIZE) / 2)
static int splash_x(int svg_x) { return SPLASH_X + (svg_x - 100) * SPLASH_SIZE / 824; }
static int splash_y(int svg_y) { return SPLASH_ICON_Y + (svg_y - 100) * SPLASH_SIZE / 824; }
static color_t disc_color;
static int disc_r;
static void disc(int cx, int cy) {  // a filled circle, by rows
  for (int dy = -disc_r; dy <= disc_r; dy++) {
    int half = 0;
    while ((half + 1) * (half + 1) + dy * dy <= disc_r * disc_r) half++;
    gfx_fill(cx - half, cy + dy, 2 * half + 1, 1, disc_color);
  }
}
// The icon's body: a rounded square `inset` px inside the 160-px one, by rows.
static void splash_body(int inset, color_t color) {
  const int size = SPLASH_SIZE - 2 * inset, r = 185 * SPLASH_SIZE / 824 - inset;
  for (int row = 0; row < size; row++) {
    const int dy = row < r ? r - row : row >= size - r ? row - (size - r - 1) : 0;
    int in = 0;
    while (in < r && (r - in) * (r - in) + dy * dy > r * r) in++;
    if (!dy) in = 0;
    gfx_fill(SPLASH_X + inset + in, SPLASH_ICON_Y + inset + row, size - 2 * in, 1, color);
  }
}
// One of icon.svg's cubic curves (in its own units), drawn with the round brush in 32 straight pieces.
static void splash_curve(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3) {
  int px = splash_x(x0), py = splash_y(y0);
  for (int k = 1; k <= 32; k++) {
    const float u = (float)k / 32, v = 1 - u;
    const float x = v * v * v * x0 + 3 * v * v * u * x1 + 3 * v * u * u * x2 + u * u * u * x3;
    const float y = v * v * v * y0 + 3 * v * v * u * y1 + 3 * v * u * u * y2 + u * u * u * y3;
    const int nx = splash_x((int)(x + 0.5f)), ny = splash_y((int)(y + 0.5f));
    gfx_line_each(px, py, nx, ny, disc);
    px = nx;
    py = ny;
  }
}
void draw_splash(void) {
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  splash_body(0, COLOR_ICON_EDGE);  // icon.svg's thin edge, so the near-black body shows on the black screen
  splash_body(1, COLOR_ICON_BODY);
  // The M, 72 px wide in icon.svg: M230 790 V270 C390 270 440 660 512 660 C584 660 634 270 794 270 V790
  disc_color = COLOR_ICON_TRACE;
  disc_r = 36 * SPLASH_SIZE / 824;
  gfx_line_each(splash_x(230), splash_y(790), splash_x(230), splash_y(270), disc);
  splash_curve(230, 270, 390, 270, 440, 660, 512, 660);
  splash_curve(512, 660, 584, 660, 634, 270, 794, 270);
  gfx_line_each(splash_x(794), splash_y(270), splash_x(794), splash_y(790), disc);
  disc_color = COLOR_ICON_DOT;  // the match
  disc_r = 62 * SPLASH_SIZE / 824;
  disc(SPLASH_DOT_X, SPLASH_DOT_Y);
  const char *name = "Matchet";
  gfx_text((SCREEN_W - gfx_text_width(name, &font_body)) / 2, SPLASH_ICON_Y + SPLASH_SIZE + 16, name, &font_body, COLOR_WHITE);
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

// A measured point or a sweep's end, to the kHz (UI review 2026-12-15): 20.36325 MHz reads as 20.363.
static void format_mhz_khz(char *out, size_t size, uint32_t hz) {
  format_mhz(out, size, (uint32_t)(((uint64_t)hz + 500) / 1000 * 1000));
}

// "low-high MHz": to the kHz, or `exact` for a rule's edges (15.205's 156.52475-156.52525 must stay whole).
static void mhz_range(char *out, size_t size, uint32_t low, uint32_t high, bool exact) {
  void (*mhz)(char *, size_t, uint32_t) = exact ? format_mhz : format_mhz_khz;
  char *p = out, *end = out + size, part[16];
  mhz(part, sizeof part, low);
  put(&p, end, part);
  put(&p, end, "-");
  mhz(part, sizeof part, high);
  put(&p, end, part);
  put(&p, end, " MHz");
}

// The restricted-band notice for start..stop, three lines from y, if the range touches one (a notice,
// never a refusal).
static void restricted_notice(int y, uint32_t start, uint32_t stop) {
  uint32_t low, high;
  if (!restricted_overlap(start, stop, &low, &high)) return;
  char line[48];
  mhz_range(line, sizeof line, low, high, true);  // its own line: 156.52475-156.52525 is long
  gfx_text(4, y, "Restricted band", &font_body, COLOR_NOTICE);
  gfx_text(4, y + LINE_H, line, &font_body, COLOR_NOTICE);
  gfx_text(4, y + 2 * LINE_H, "47 CFR 15.205(a): keep it brief", &font_body, COLOR_NOTICE);
}

static void button(int which, const char *label, bool focused) {
  int x = buttons[which].x, y = buttons[which].y, w = buttons[which].w;
  gfx_fill(x, y, w, BUTTON_H, focused ? COLOR_SELECTED : COLOR_BUTTON);
  gfx_text(x + (w - gfx_text_width(label, &font_body)) / 2, y + (BUTTON_H - font_body.height) / 2,
           label, &font_body, ink(focused, COLOR_WHITE));
}

// A button as a part (screens_keep): drawn only when its label or focus changed.
static void part_button(unsigned part, int which, const char *label, bool focused) {
  if (part_changed(part, sig_num(sig_num(sig_text(SIG_START, label), focused), which))) button(which, label, focused);
}

// Good, close or high (tune.h swr_zone): green, yellow or red text. No reading: white.
static color_t zone_color(float swr) {
  const swr_zone_t z = swr_zone(swr);
  return z == SWR_GOOD ? COLOR_GOOD : z == SWR_CLOSE ? COLOR_OK : z == SWR_HIGH ? COLOR_POOR : COLOR_WHITE;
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
// Parts: 0 the name, 1 the sweep and notice, 2-4 the buttons.
void draw_preset_detail(unsigned preset, unsigned focus, bool can_tune, bool can_calibrate) {
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  char line[48];
  clear_screen();
  title(p->name);
  if (block_changed(1, sig_num(SIG_START, preset), TITLE_H, buttons[2].y - TITLE_H)) {
    mhz_range(line, sizeof line, p->start, p->stop, false);
    gfx_text(4, 4 + 2 * LINE_H, line, &font_body, COLOR_WHITE);
    restricted_notice(4 + 4 * LINE_H, p->start, p->stop);
  }
  part_button(2, 0, "Back", focus == BUTTON_BACK);
  if (can_tune) part_button(3, 1, "Chart", focus == BUTTON_CHART);
  if (can_calibrate) part_button(4, 2, "Calibrate", focus == BUTTON_CALIBRATE);  // just above Back and Chart
}

int preset_detail_button_at(int x, int y, bool can_tune, bool can_calibrate) {
  if (on_button(0, x, y)) return BUTTON_BACK;
  if (can_tune && on_button(1, x, y)) return BUTTON_CHART;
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
// Parts: 0 the title, 1 ... the rows, the last the focused range's frequencies and notice under them.
void draw_cal_range(unsigned preset, unsigned focus, const cal_slot_t *slot) {
  char line[48];
  clear_screen();
  title("Calibrate");
  for (unsigned i = 0; i <= CAL_RANGE_ONE_BAND && 1 + i < PARTS - 1; i++) {  // the wide ranges, then Cancel
    if (i < CAL_RANGE_ONE_BAND) range_label(line, sizeof line, i, preset);
    const char *label = i < CAL_RANGE_ONE_BAND ? line : "Cancel";
    if (!part_changed(1 + i, sig_num(sig_text(SIG_START, label), i == focus))) continue;
    int y = TITLE_H + (int)i * ROW_H;
    gfx_fill(0, y, SCREEN_W, ROW_H, i == focus ? COLOR_SELECTED : COLOR_BLACK);
    gfx_text(8, y + (ROW_H - font_body.height) / 2, label, &font_body, ink(i == focus, COLOR_WHITE));
  }
  int y = TITLE_H + (CAL_RANGE_ONE_BAND + 1) * ROW_H + 8;
  uint32_t sig = sig_num(sig_num(SIG_START, preset), focus);
  if (slot) sig = sig_num(sig_num(sig_num(sig, slot->saved), slot->start), slot->stop);
  if (!block_changed(PARTS - 1, sig, y, SCREEN_H - y) || focus >= CAL_RANGE_ONE_BAND) return;
  cal_range_t r = cal_range(focus, preset);
  mhz_range(line, sizeof line, r.start, r.stop, false);
  gfx_text(4, y, line, &font_body, COLOR_WHITE);
  if (slot) {  // saving replaces what the slot holds (range r is slot r)
    char *p = line, *end = line + sizeof line;
    put(&p, end, "Slot ");
    put_uint(&p, end, focus + 1, 1);
    if (slot->saved) { put(&p, end, " now: "); mhz_range(p, (size_t)(end - p), slot->start, slot->stop, false); }
    else put(&p, end, " is empty");
    gfx_text(4, y + LINE_H, line, &font_body, COLOR_WHITE);
    y += LINE_H;
  }
  restricted_notice(y + LINE_H + 4, r.start, r.stop);
}

void draw_cal_slot(unsigned preset, unsigned focus, const cal_slot_t *slots) {
  char line[48], *p = line, *end = line + sizeof line;
  clear_screen();
  put(&p, end, "Save ");
  put(&p, end, presets[preset < PRESET_COUNT ? preset : 0].name);
  put(&p, end, " in");
  title(line);
  for (unsigned i = 0; i <= CAL_RANGE_COUNT && 1 + i < PARTS; i++) {  // the slots, then Cancel
    p = line;
    if (i == CAL_RANGE_COUNT) put(&p, end, "Cancel");
    else {
      put(&p, end, "Slot ");
      put_uint(&p, end, i + 1, 1);
      if (slots && slots[i].saved) { put(&p, end, ": "); mhz_range(p, (size_t)(end - p), slots[i].start, slots[i].stop, false); }
      else if (slots) put(&p, end, ": empty");
    }
    if (!part_changed(1 + i, sig_num(sig_text(SIG_START, line), i == focus))) continue;
    int y = TITLE_H + (int)i * ROW_H;
    gfx_fill(0, y, SCREEN_W, ROW_H, i == focus ? COLOR_SELECTED : COLOR_BLACK);
    gfx_text(8, y + (ROW_H - font_body.height) / 2, line, &font_body, ink(i == focus, COLOR_WHITE));
  }
}

int cal_slot_row_at(int x, int y) {
  if (x < 0 || x >= SCREEN_W || y < TITLE_H) return -1;
  int row = (y - TITLE_H) / ROW_H;
  return row <= CAL_RANGE_COUNT ? row : -1;
}

int cal_range_row_at(int x, int y) {
  if (x < 0 || x >= SCREEN_W || y < TITLE_H) return -1;
  int row = (y - TITLE_H) / ROW_H;
  return row <= CAL_RANGE_ONE_BAND ? row : -1;
}

// An arrow up to the port, its shaft centered on x (the port's place on the case is checked on the unit).
static void arrow_up(int x, int top) {
  for (int i = 0; i < 12; i++) gfx_fill(x - i, top + i, 2 * i + 1, 1, COLOR_WHITE);
  gfx_fill(x - 3, top + 12, 7, 24, COLOR_WHITE);
}

static const char *const standard_names[] = {"OPEN", "SHORT", "LOAD", "THRU"};

// One step: which part goes on PORT 1, and what the last try read like if it wasn't taken.
void draw_cal_step(unsigned range, unsigned preset, standard_t standard, cal_verdict_t verdict, unsigned focus,
                   bool unsaved) {
  char line[48], *p = line, *end = line + sizeof line;
  const unsigned s = standard <= STANDARD_THRU ? standard : STANDARD_OPEN;
  const bool thru = s == STANDARD_THRU;
  // Parts: 1 the range and "Step 1 of 3" (that line straddles the title's), 5 the arrow to the port (the
  // same every step), 6 which part to attach, 2 what the last try read like, 3 and 4 the buttons.
  clear_screen();
  range_label(line, sizeof line, range, preset);
  if (block_changed(1, sig_num(sig_text(SIG_START, line), s), 0, 4 + 2 * LINE_H)) {
    gfx_text(4, 4, line, &font_body, COLOR_WHITE);
    p = line;
    put(&p, end, "Step ");
    put_uint(&p, end, s + 1, 1);
    put(&p, end, " of 4");
    if (thru) put(&p, end, ", optional");
    gfx_text(4, 4 + LINE_H, line, &font_body, COLOR_WHITE);
  }
  if (block_changed(5, sig_num(SIG_START, thru), 58, 98 + LINE_H - 58)) {
    arrow_up(SCREEN_W / 2, 58);
    const char *port = thru ? "PORT 1 to PORT 2" : "PORT 1";
    gfx_text((SCREEN_W - gfx_text_width(port, &font_body)) / 2, 98, port, &font_body, COLOR_WHITE);
  }
  if (block_changed(6, sig_num(SIG_START, s), 140, 2 * LINE_H)) {
    p = line;
    put(&p, end, thru ? "A short cable between" : "Attach the ");
    if (!thru) put(&p, end, standard_names[s]);
    gfx_text(4, 140, line, &font_body, COLOR_WHITE);
    gfx_text(4, 140 + LINE_H, thru ? "them: for port 2 tests" : "then press Measure", &font_body, COLOR_WHITE);
  }
  const char *first = NULL, *second = "Screw it on fully, try again";  // a loose part reads as the wrong one
  switch (verdict) {
    case READS_LIKE_OPEN:  first = "That reads like an OPEN"; second = "(or nothing attached)"; break;
    case READS_LIKE_SHORT: first = "That reads like a SHORT"; break;
    case READS_LIKE_LOAD:  first = "That reads like a LOAD"; break;
    case OPEN_READ_LIKE_LOAD: first = "Step 1 read like a LOAD"; break;  // back on step 1 (controls.c)
    case MEASURE_FAILED:   first = "Measuring didn't finish"; second = "Press Measure to try again"; break;
    case NOTHING_ARRIVES:  first = "Nothing arrives at PORT 2"; second = "Check the cable, try again"; break;
    case MEASURED:
      if (unsaved) { first = "The calibration in use"; second = "isn't saved: Cancel can't keep it"; }
      break;
  }
  if (block_changed(2, sig_num(sig_num(SIG_START, verdict), unsaved), 196, 2 * LINE_H) && first) {
    gfx_text(4, 196, first, &font_body, COLOR_NOTICE);
    gfx_text(4, 196 + LINE_H, second, &font_body, COLOR_NOTICE);
  }
  block_changed(8, sig_num(SIG_START, thru), buttons[0].y, BUTTON_H);  // two buttons or three: the row cleared
  if (thru) {  // three along the bottom (parts 3, 4 and 7)
    part_button(3, 5, "Measure", focus == 0);
    part_button(4, 6, "Skip", focus == 1);
    part_button(7, 7, "Cancel", focus == 2);
  } else {
    part_button(3, 0, "Measure", focus == 0);
    part_button(4, 1, "Cancel", focus == 1);
  }
}

int cal_step_button_at(int x, int y, bool thru) {
  if (!thru) return button_at(x, y, 2);
  for (int b = 0; b < 3; b++)
    if (on_button(5 + b, x, y)) return b;
  return -1;
}

void draw_cal_done(unsigned range, unsigned preset, unsigned slot, bool saved) {
  char line[48], *p = line, *end = line + sizeof line;
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  if (saved) {
    put(&p, end, "Saved: ");
    range_label(p, (size_t)(end - p), range, preset);
    gfx_text(4, 4, line, &font_body, COLOR_WHITE);
    cal_range_t r = cal_range(range, preset);
    mhz_range(line, sizeof line, r.start, r.stop, false);
    gfx_text(4, 4 + LINE_H, line, &font_body, COLOR_WHITE);
    p = line;
    put(&p, end, "In slot ");
    put_uint(&p, end, slot + 1, 1);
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

// Scratch for drawing a whole screen: static, as the NanoVNA's sweep thread has a small stack,
// and shared, as RAM is short and one screen draws at a time.
static union { chart_view_t chart; check_view_t check; transformer_view_t transformer;
                cable_view_t cable; echo_view_t echo; field_view_t field; } scratch;

// Charts.
static int chart_x(uint32_t from, uint32_t to, uint32_t hz) {
  if (hz < from) hz = from;
  if (hz > to) hz = to;
  return CHART_LEFT + (int)(((uint64_t)(hz - from) * (uint64_t)(CHART_RIGHT - CHART_LEFT) + (to - from) / 2) / (to - from));
}

bool chart_tap_hz(int x, int y, uint32_t from, uint32_t to, uint32_t *hz) {
  if (x < CHART_LEFT - 8 || x > CHART_RIGHT + 8 || y < CHART_TOP - 8 || y > CHART_BOTTOM + 8 || to <= from) return false;
  if (x < CHART_LEFT) x = CHART_LEFT;
  if (x > CHART_RIGHT) x = CHART_RIGHT;
  *hz = from + (uint32_t)(((uint64_t)(x - CHART_LEFT) * (to - from) + (CHART_RIGHT - CHART_LEFT) / 2) / (CHART_RIGHT - CHART_LEFT));
  return true;
}

int chart_band_x(unsigned preset, uint32_t hz) {
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  uint32_t from, to;
  tune_graph_range(p->start, p->stop, p->low, p->high, &from, &to);
  return chart_x(from, to, hz);
}

// The scale's labeled steps below its top, each with a grid line: a quarter of the scale apart (30 px,
// room for the 21 px labels), at round values (UI review 2026-12-15: two labels were too few).
#define SCALE_STEPS 4
// `between`: a line every this many tenths too, unlabeled (user 2026-12-15: more granular under 10).
typedef struct { uint8_t top; uint8_t tenths[SCALE_STEPS]; uint8_t between; } scale_steps_t;
static const scale_steps_t *scale_steps(unsigned top) {
  static const scale_steps_t steps[] = {
    {3, {15, 20, 25}, 0}, {5, {20, 30, 40}, 5}, {10, {20, 40, 60, 80}, 10}};
  for (unsigned i = 0; i < sizeof steps / sizeof *steps; i++)
    if (steps[i].top == top) return &steps[i];
  return NULL;
}
// The top label sits this high: 6 px above the graph, in the strip under the big value (it ends at 97),
// so the step below it (30.5 px down) has room.
#define TOP_LABEL_Y (CHART_TOP - 6)

int chart_swr_y(float swr, unsigned top) {
  if (swr < 1.0f) return -1;  // TUNE_NO_READING
  if (top < 3) top = 3;
  if (swr > (float)top) swr = (float)top;
  return CHART_BOTTOM - (int)((swr - 1.0f) / (float)(top - 1) * (float)(CHART_BOTTOM - CHART_TOP) + 0.5f);
}

bool chart_smith_point(const float gamma[2], int *x, int *y) {
  if (!tune_gamma_ok(gamma)) return false;
  float re = gamma[0], im = gamma[1];
  const float g2 = re * re + im * im;
  if (g2 > 1.0f) {  // outside the circle (a bad calibration): on its edge, in the same direction
    float lo = 0.0f, hi = 1.0f;  // 1 / |gamma| (under 1 here) by halving: no square root needed
    for (int i = 0; i < 20; i++) { const float s = (lo + hi) / 2; if (s * s * g2 > 1.0f) hi = s; else lo = s; }
    re *= lo;
    im *= lo;
  }
  *x = SMITH_X + (int)(re * SMITH_R + (re < 0 ? -0.5f : 0.5f));
  *y = SMITH_Y - (int)(im * SMITH_R + (im < 0 ? -0.5f : 0.5f));
  return true;
}

// What's behind a pixel: the SWR graph's zones inside it, black elsewhere. Erasing the old trace paints
// this, so the zones show through again.
static const chart_view_t *behind_view;
static uint8_t bar_x0, bar_x1;  // the 2:1 bar on the screen now (0: none)
#define BAR_Y (CHART_BOTTOM + 2)
#define BAR_H 2
static color_t chart_behind(int x, int y) {
  const chart_view_t *v = behind_view;
  if (bar_x0 && y >= BAR_Y && y < BAR_Y + BAR_H && x >= bar_x0 && x <= bar_x1) return COLOR_GOOD;
  if (v->smith || x < CHART_LEFT || x > CHART_RIGHT || y < CHART_TOP || y > CHART_BOTTOM) return COLOR_BLACK;
  if (y >= chart_swr_y(1.5f, v->top)) return COLOR_ZONE_GOOD;
  if (y >= chart_swr_y(4.0f, v->top)) return COLOR_ZONE_OK;
  return COLOR_ZONE_POOR;
}

static color_t pen;
static bool erasing;
static void chart_dot(int x, int y) { gfx_fill(x, y, 1, 1, erasing ? chart_behind(x, y) : pen); }

// The zones, the grid and its labels, and the band's edges. Drawing them again leaves them as they were.
static void chart_grid(const chart_view_t *v, bool zones) {
  const color_t grid = COLOR_GRID, band = COLOR_BAND;
  if (v->smith) {
    gfx_circle(SMITH_X, SMITH_Y, SMITH_R, grid);
    gfx_line(SMITH_X - SMITH_R, SMITH_Y, SMITH_X + SMITH_R, SMITH_Y, grid);  // resistance only
    gfx_circle(SMITH_X + SMITH_R / 2, SMITH_Y, SMITH_R / 2, grid);           // r = 1: 50 ohm resistance
    gfx_circle(SMITH_X, SMITH_Y, SMITH_R / 3, band);                         // SWR 2: |gamma| 1/3
    return;
  }
  const int good = chart_swr_y(1.5f, v->top), ok = chart_swr_y(4.0f, v->top), w = CHART_RIGHT - CHART_LEFT + 1;
  if (zones) {
    gfx_fill(CHART_LEFT, good, w, CHART_BOTTOM - good + 1, COLOR_ZONE_GOOD);
    gfx_fill(CHART_LEFT, ok, w, good - ok, COLOR_ZONE_OK);
    gfx_fill(CHART_LEFT, CHART_TOP, w, ok - CHART_TOP, COLOR_ZONE_POOR);
  }
  const scale_steps_t *steps = scale_steps(v->top);
  for (unsigned j = 0; steps && j < SCALE_STEPS && steps->tenths[j]; j++)
    gfx_line(CHART_LEFT, chart_swr_y(steps->tenths[j] / 10.0f, v->top), CHART_RIGHT,
             chart_swr_y(steps->tenths[j] / 10.0f, v->top), grid);
  for (unsigned t = 10u + (steps ? steps->between : 0); steps && steps->between && t < v->top * 10u; t += steps->between)
    gfx_line(CHART_LEFT, chart_swr_y(t / 10.0f, v->top), CHART_RIGHT, chart_swr_y(t / 10.0f, v->top), grid);
  gfx_line(CHART_LEFT, CHART_TOP, CHART_LEFT, CHART_BOTTOM, band);  // the band's edges: the graph's sides
  gfx_line(CHART_RIGHT, CHART_TOP, CHART_RIGHT, CHART_BOTTOM, band);
  gfx_line(CHART_LEFT, CHART_BOTTOM + 1, CHART_RIGHT, CHART_BOTTOM + 1, grid);  // the floor: SWR 1 sits on it
}

// The labels around the SWR graph: its scale on the left, the band's edges under it. Drawn with the whole
// screen only: nothing else draws there.
static void chart_labels(const chart_view_t *v) {
  if (v->smith) return;
  char text[12], *q;
  const scale_steps_t *steps = scale_steps(v->top);
  for (unsigned j = 0; steps && j <= SCALE_STEPS; j++) {  // each step's line, then the top
    const unsigned tenths = j < SCALE_STEPS && steps->tenths[j] ? steps->tenths[j] : v->top * 10u;
    q = text;
    put_uint(&q, text + sizeof text, tenths / 10, 1);
    if (tenths % 10) { put(&q, text + sizeof text, "."); put_uint(&q, text + sizeof text, tenths % 10, 1); }
    int y = chart_swr_y(tenths / 10.0f, v->top) - font_body.height / 2;
    if (y < TOP_LABEL_Y) y = TOP_LABEL_Y;  // the top's label, a little up into the free strip above
    gfx_text(CHART_LEFT - 4 - gfx_text_width(text, &font_body), y, text, &font_body, COLOR_WHITE);
    if (tenths == v->top * 10u) break;
  }
  // The band's edges (or a Home chart's ends) under the graph's corners.
  char high[12];
  format_mhz(text, sizeof text, v->from);
  format_mhz(high, sizeof high, v->to);
  gfx_text(CHART_LEFT, CHART_BOTTOM + 4, text, &font_body, COLOR_BAND);
  gfx_text(CHART_RIGHT + 1 - gfx_text_width(high, &font_body), CHART_BOTTOM + 4, high, &font_body, COLOR_BAND);
}

// The trace, 2 px thick (the point and the one above it), and the cursor's 5 x 5 square on it, in `color`
// and COLOR_NOTICE or, erasing, in what's behind them.
static void chart_trace(const chart_view_t *v, bool erase, color_t color) {
  behind_view = v;
  erasing = erase;
  pen = color;
  for (unsigned i = 0; i < v->count; i++) {
    if (v->y[i] == CHART_NONE) continue;
    if (i + 1 < v->count && v->y[i + 1] != CHART_NONE) {
      gfx_line_each(v->x[i], v->y[i], v->x[i + 1], v->y[i + 1], chart_dot);
      gfx_line_each(v->x[i], v->y[i] - 1, v->x[i + 1], v->y[i + 1] - 1, chart_dot);
    } else if (i == 0 || v->y[i - 1] == CHART_NONE) {  // on its own
      chart_dot(v->x[i], v->y[i]);
      chart_dot(v->x[i], v->y[i] - 1);
    }
  }
  if (v->cursor < v->count && v->y[v->cursor] != CHART_NONE) {
    pen = COLOR_NOTICE;
    for (int dy = -2; dy <= 2; dy++)
      for (int dx = -2; dx <= 2; dx++) chart_dot(v->x[v->cursor] + dx, v->y[v->cursor] + dy);
  }
}

static bool same_points(const chart_view_t *a, const chart_view_t *b) {
  return a->count == b->count && a->smith == b->smith && a->top == b->top &&
         memcmp(a->x, b->x, a->count) == 0 && memcmp(a->y, b->y, a->count) == 0;
}
static bool same_trace(const chart_view_t *a, const chart_view_t *b) { return a->cursor == b->cursor && same_points(a, b); }

// "7.157 MHz": to the kHz, plenty for a glance.
static void put_khz(char **q, char *end, uint32_t hz) {
  format_mhz(*q, (size_t)(end - *q), (hz + 500) / 1000 * 1000);
  *q += strlen(*q);
  put(q, end, " MHz");
}

static void chart_slot(tune_slot_t *s, int x, int y, const char *text, const font_t *font, color_t color) {
  char *q = s->text;
  put(&q, s->text + sizeof s->text, text);
  s->x = (int16_t)x;
  s->y = (int16_t)y;
  s->font = font;
  s->color = color;
}

// The SWR graph is the band (or the sweep, tune_graph_range): points in the margins go, except the last one
// before the band and the first after it, which move to the band's edge, at the SWR the line between them
// and the band's point crosses it.
static void chart_crop_to_band(chart_view_t *v, const preset_t *p) {
  uint32_t from, to;
  tune_graph_range(p->start, p->stop, p->low, p->high, &from, &to);
  uint8_t y[TUNE_POINTS];
  memcpy(y, v->y, v->count);
  for (unsigned i = 0; i < v->count; i++) {
    const uint32_t hz = tune_hz(p->start, p->stop, v->count, i);
    if (hz >= from && hz <= to) continue;
    v->y[i] = CHART_NONE;
    const int next = hz < from ? (int)i + 1 : (int)i - 1;  // its neighbor toward the band
    if (next < 0 || next >= (int)v->count || y[i] == CHART_NONE || y[next] == CHART_NONE) continue;
    const uint32_t nhz = tune_hz(p->start, p->stop, v->count, (unsigned)next);
    if (nhz < from || nhz > to) continue;  // not next to the band
    const uint32_t edge = hz < from ? from : to;
    const float f = (float)(hz < from ? edge - hz : hz - edge) / (float)(hz < from ? nhz - hz : hz - nhz);
    v->y[i] = (uint8_t)((float)y[i] + f * ((float)y[next] - (float)y[i]) + 0.5f);
    v->x[i] = (uint8_t)(hz < from ? CHART_LEFT : CHART_RIGHT);
  }
}

// The 2:1 bandwidth (2:1 criteria 1-3): the bar under the graph, cropped to it, and the words centered
// between the edge labels when there's room for them.
static void chart_span(chart_view_t *v, const tune_t *t, uint32_t start, uint32_t stop, uint32_t low, uint32_t high) {
  const span_t s = tune_span(t->gamma, v->count, start, stop);
  if (!s.found) return;
  const int x0 = chart_x(v->from, v->to, s.low), x1 = chart_x(v->from, v->to, s.high);
  if (x1 > x0) { v->span_x0 = (uint8_t)x0; v->span_x1 = (uint8_t)x1; }
  char words[24], from[12], to[12];
  format_span(words, sizeof words, &s, low, high);
  format_mhz(from, sizeof from, v->from);
  format_mhz(to, sizeof to, v->to);
  const int w = gfx_text_width(words, &font_body), x = (CHART_LEFT + CHART_RIGHT + 1 - w) / 2;
  if (x >= CHART_LEFT + gfx_text_width(from, &font_body) + 6 && x + w <= CHART_RIGHT + 1 - gfx_text_width(to, &font_body) - 6)
    chart_slot(&v->slot[7], x, CHART_BOTTOM + 4, words, &font_body, COLOR_GOOD);
}

// Slots: 0 the preset, 1 "Restricted band" beside it, 2 "Best SWR at ...", 3 its value big under it (wide
// values don't fit beside "at 1240.001 MHz"), 4-5 beside the value which way to trim and about how much,
// 6 the cursor's frequency and SWR under the graph.
void chart_view(const ui_state_t *ui, chart_view_t *v) {
  const unsigned preset = ui->selected < PRESET_COUNT ? ui->selected : 0;
  const preset_t *p = &presets[preset];
  const tune_t *t = &ui->tune;
  char line[32], value[8], *q, *end = line + sizeof line;
  for (int i = 0; i < CHART_SLOTS; i++) chart_slot(&v->slot[i], 0, 0, "", &font_body, COLOR_WHITE);
  v->span_x0 = v->span_x1 = 0;
  v->any = ui->screen == SCREEN_SWEEP;
  // The sweep and what the SWR graph spans: a band's, or all of a Home chart's.
  uint32_t start = p->start, stop = p->stop;
  if (v->any) { start = v->from = ui->sweep.start; stop = v->to = ui->sweep.stop; }
  else tune_graph_range(p->start, p->stop, p->low, p->high, &v->from, &v->to);
  if (v->any && start >= stop) stop = start + 1;  // never: the setup keeps them apart; no division by 0 if so
  v->preset = (uint8_t)preset;
  v->smith = ui->smith;
  v->focus = (uint8_t)ui->focus;
  v->antenna = preset < ANTENNA_PRESETS && ui->antenna[preset] < ANTENNA_TYPES ? ui->antenna[preset] : ANTENNA_DIPOLE;
  v->count = (uint8_t)(t->count < 2 ? 0 : t->count);
  v->top = (uint8_t)(t->top ? t->top : 5);
  uint32_t low, high;
  if (v->any) {  // the range as the title; a restricted one's notice on the bottom line (the title is long)
    char hz[16];
    q = line;
    format_hz(hz, sizeof hz, start); put(&q, end, hz); put(&q, end, "-");
    format_hz(hz, sizeof hz, stop); put(&q, end, hz);
    chart_slot(&v->slot[0], 4, 4, line, &font_body, COLOR_WHITE);
    if (restricted_overlap(start, stop, &low, &high))
      chart_slot(&v->slot[1], 4, 254, "Restricted band: keep it brief", &font_body, COLOR_NOTICE);
  } else {
    chart_slot(&v->slot[0], 4, 4, p->name, &font_body, COLOR_WHITE);
    if (restricted_overlap(p->start, p->stop, &low, &high))
      chart_slot(&v->slot[1], SCREEN_W - 4 - gfx_text_width("Restricted band", &font_body), 4, "Restricted band",
                 &font_body, COLOR_NOTICE);
  }
  bool any = false;
  for (unsigned i = 0; i < v->count; i++) {
    const uint32_t hz = tune_hz(start, stop, v->count, i);
    int x = chart_x(v->from, v->to, hz), y = chart_swr_y(tune_swr(t->gamma[i]), v->top);
    if (ui->smith && !chart_smith_point(t->gamma[i], &x, &y)) y = -1;
    v->x[i] = (uint8_t)x;
    v->y[i] = y < 0 ? CHART_NONE : (uint8_t)y;
    any |= y >= 0;
  }
  v->cursor = CHART_NONE;  // only on the graph: the controls keep it there
  if (t->cursor < v->count) {
    const uint32_t hz = tune_hz(start, stop, v->count, t->cursor);
    if (hz >= v->from && hz <= v->to) v->cursor = (uint8_t)t->cursor;
  }
  if (!ui->smith && !v->any) chart_crop_to_band(v, p);
  if (v->count == 0) { chart_slot(&v->slot[3], 4, 48, "Sweeping...", &font_body, COLOR_WHITE); return; }
  dip_t dip = tune_dip(t->gamma, v->count);
  if (!any || !dip.found) { chart_slot(&v->slot[3], 4, 48, "No reading", &font_body, COLOR_NOTICE); return; }
  if (!ui->smith) chart_span(v, t, start, stop, v->any ? 0 : p->low, v->any ? 0 : p->high);
  if (v->any) {  // one line for the best; the cursor's two where a band's big value is
    char hz[16];
    format_swr(value, sizeof value, dip.swr);
    q = line;
    put(&q, end, "Best SWR ");
    put(&q, end, value);
    if (dip.swr < 9.995f) {
      put(&q, end, " at ");
      format_hz(hz, sizeof hz, tune_hz(start, stop, v->count, dip.index));
      put(&q, end, hz);
    }
    chart_slot(&v->slot[2], 4, 26, line, &font_body, zone_color(dip.swr));
    if (t->cursor >= v->count) return;
    q = line;
    put(&q, end, "Cursor ");
    format_hz(hz, sizeof hz, tune_hz(start, stop, v->count, t->cursor));
    put(&q, end, hz);
    chart_slot(&v->slot[4], 4, 52, line, &font_body, COLOR_NOTICE);
    char z[24];
    q = line;
    if (format_swr(value, sizeof value, tune_swr(t->gamma[t->cursor])) && format_impedance(z, sizeof z, t->gamma[t->cursor])) {
      put(&q, end, "SWR ");
      put(&q, end, value);
      put(&q, end, "  ");
      put(&q, end, z);
    } else {
      put(&q, end, "No reading here");
    }
    chart_slot(&v->slot[5], 4, 74, line, &font_body, COLOR_WHITE);
    return;
  }
  // The headline: where the best SWR is, then its value big.
  format_swr(value, sizeof value, dip.swr);
  q = line;
  put(&q, end, "Best SWR");
  if (dip.swr < 9.995f) {
    put(&q, end, " at ");
    put_khz(&q, end, tune_hz(p->start, p->stop, v->count, dip.index));
  }
  chart_slot(&v->slot[2], 4, 26, line, &font_body, COLOR_WHITE);
  chart_slot(&v->slot[3], 4, 50, value, &font_big, zone_color(dip.swr));
  const int x = 4 + gfx_text_width(value, &font_big) + 10;  // beside the value
  if (dip.swr >= 9.995f) {  // off the scale everywhere: no dip to trim to
    chart_slot(&v->slot[4], x, 52, "Check the", &font_body, COLOR_NOTICE);
    chart_slot(&v->slot[5], x, 74, "antenna", &font_body, COLOR_NOTICE);
  } else {
    const uint32_t hz = tune_hz(p->start, p->stop, v->count, dip.index);
    const dip_side_t side = tune_side(hz, p->low, p->high);
    const bool past = side != DIP_IN && (dip.index == 0 || dip.index + 1 == v->count);  // the dip is further out
    static const char *const ways[] = {"Shorten about", "In the band", "Lengthen about"};
    chart_slot(&v->slot[4], x, 52, past ? (side == DIP_BELOW ? "Shorten" : "Lengthen") : ways[side], &font_body,
               side == DIP_IN ? COLOR_GOOD : COLOR_NOTICE);
    if (past) {
      chart_slot(&v->slot[5], x, 74, "past the sweep", &font_body, COLOR_NOTICE);
    } else if (side != DIP_IN && v->antenna == ANTENNA_OTHER) {  // loaded or coiled: only the percent
      const unsigned tenths = tune_trim_tenths(hz, p->low, p->high);
      q = line;
      put_uint(&q, end, tenths / 10, 1);
      put(&q, end, ".");
      put_uint(&q, end, tenths % 10, 1);
      put(&q, end, "%");
      chart_slot(&v->slot[5], x, 74, line, &font_body, COLOR_NOTICE);
    } else if (side != DIP_IN) {  // a dipole's each leg, a vertical, twice for an end-fed half-wave
      const unsigned inches = tune_trim_inch_tenths(hz, p->low, p->high) * (v->antenna == ANTENNA_EFHW ? 2u : 1u);
      format_length(line, sizeof line, inches);
      q = line + strlen(line);
      if (v->antenna == ANTENNA_DIPOLE) put(&q, end, "/leg");  // short: it sits beside values as wide as "8.00"
      chart_slot(&v->slot[5], x, 74, line, &font_body, COLOR_NOTICE);
    }
  }
  for (int i = 4; i <= 5; i++) {  // beside a wide value ("8.88") a long line moves left to stay on the screen
    tune_slot_t *s = &v->slot[i];
    const int w = s->text[0] ? gfx_text_width(s->text, s->font) : 0;
    if (s->x + w > SCREEN_W - 4) s->x = (int16_t)(SCREEN_W - 4 - w);
  }
  if (t->cursor < v->count) {  // the cursor, under the graph
    q = line;
    put(&q, end, "Cursor ");
    put_khz(&q, end, tune_hz(p->start, p->stop, v->count, t->cursor));
    put(&q, end, ": ");
    if (format_swr(value, sizeof value, tune_swr(t->gamma[t->cursor]))) { put(&q, end, "SWR "); put(&q, end, value); }
    else put(&q, end, "no reading");
    chart_slot(&v->slot[6], 4, 254, line, &font_body, COLOR_WHITE);
  }
}

static const char *const antenna_names[ANTENNA_TYPES] = {"Dipole", "Vertical", "EFHW", "Other"};

static void chart_buttons(const chart_view_t *v) {
  const char *const sw = v->smith ? "SWR" : "Smith";
  if (v->any) {  // no band: no antenna type to trim for, no Field view
    button(5, "Back", v->focus == CHART_FOCUS_BACK);
    button(6, sw, v->focus == CHART_FOCUS_SWITCH);
    return;
  }
  button(8, "Back", v->focus == CHART_FOCUS_BACK);
  button(9, sw, v->focus == CHART_FOCUS_SWITCH);
  button(10, antenna_names[v->antenna < ANTENNA_TYPES ? v->antenna : 0], v->focus == CHART_FOCUS_TYPE);
  button(11, "Field", v->focus == CHART_FOCUS_FIELD);
}

void draw_chart_view(const chart_view_t *before, const chart_view_t *now) {
  // Another chart or scale: start over (a press did it, or the reading changed a lot).
  if (before && (before->smith != now->smith || before->top != now->top || before->any != now->any ||
                 before->from != now->from || before->to != now->to)) before = NULL;
  if (!before) {
    gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
    chart_labels(now);
  }
  // Erase every old line first, then draw the new ones: a line drawn first could lie where another's old
  // text is erased (found 2026-12-15: a wider big value under the old advice's place lost part of a digit).
  // A line in the same place and style keeps the letters it starts with (each letter stays in its own
  // width, no kerning), so the cursor's line doesn't blink as it moves; it's redone from the first change.
  unsigned same[CHART_SLOTS];
  for (int i = 0; i < CHART_SLOTS; i++) {
    const tune_slot_t *n = &now->slot[i], *b = before ? &before->slot[i] : NULL;
    same[i] = 0;
    if (!b) continue;
    if (b->x == n->x && b->y == n->y && b->color == n->color && b->font == n->font) {
      while (b->text[same[i]] && b->text[same[i]] == n->text[same[i]]) same[i]++;
      if (!b->text[same[i]] && !n->text[same[i]]) { same[i] = UINT_MAX; continue; }  // unchanged
      char start[sizeof n->text];
      memcpy(start, n->text, same[i]);
      start[same[i]] = 0;
      gfx_fill(n->x + gfx_text_width(start, n->font), b->y, gfx_text_width(b->text + same[i], b->font),
               b->font->height, COLOR_BLACK);
    } else if (b->text[0]) {
      gfx_fill(b->x, b->y, gfx_text_width(b->text, b->font), b->font->height, COLOR_BLACK);
    }
  }
  for (int i = 0; i < CHART_SLOTS; i++) {
    const tune_slot_t *n = &now->slot[i];
    if (same[i] == UINT_MAX || !n->text[0]) continue;
    char start[sizeof n->text];
    memcpy(start, n->text, same[i]);
    start[same[i]] = 0;
    gfx_text(n->x + gfx_text_width(start, n->font), n->y, n->text + same[i], n->font, n->color);
  }
  if (!before || before->focus != now->focus || before->antenna != now->antenna) chart_buttons(now);
  // The 2:1 bar, when it moved. It can cover the cursor's square (at SWR 1): then the trace is drawn again.
  const bool bar_moved = before && (before->span_x0 != now->span_x0 || before->span_x1 != now->span_x1);
  if (bar_moved && before->span_x0) gfx_fill(before->span_x0, BAR_Y, before->span_x1 - before->span_x0 + 1, BAR_H, COLOR_BLACK);
  if ((!before || bar_moved) && now->span_x0) gfx_fill(now->span_x0, BAR_Y, now->span_x1 - now->span_x0 + 1, BAR_H, COLOR_GOOD);
  bar_x0 = now->span_x0;
  bar_x1 = now->span_x1;
  if (before && !bar_moved && same_trace(before, now)) return;
  if (before && !bar_moved && same_points(before, now)) {  // only the cursor moved: erase its old square, not the trace
    behind_view = before;
    erasing = true;
    if (before->cursor < before->count && before->y[before->cursor] != CHART_NONE)
      for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++) chart_dot(before->x[before->cursor] + dx, before->y[before->cursor] + dy);
    chart_grid(now, false);  // the lines the square covered
    chart_trace(now, false, COLOR_WHITE);
    return;
  }
  if (before) chart_trace(before, true, COLOR_BLACK);
  chart_grid(now, !before);
  chart_trace(now, false, COLOR_WHITE);
}

void draw_chart(const ui_state_t *ui) {
  chart_view(ui, &scratch.chart);
  draw_chart_view(NULL, &scratch.chart);
}

void draw_chart_update(const ui_state_t *ui, chart_view_t *shown, bool on_lcd) {
  chart_view(ui, &scratch.chart);
  draw_chart_view(on_lcd ? shown : NULL, &scratch.chart);
  *shown = scratch.chart;
}

int chart_button_at(int x, int y) {
  // A band's four (8 to 11) or any range's two (5, 6): Back and the switch start at the same x either way.
  if (on_button(8, x, y)) return CHART_FOCUS_BACK;
  if (on_button(9, x, y)) return CHART_FOCUS_SWITCH;
  if (on_button(10, x, y)) return CHART_FOCUS_TYPE;
  if (on_button(11, x, y)) return CHART_FOCUS_FIELD;
  if (on_button(5, x, y)) return CHART_FOCUS_BACK;
  if (on_button(6, x, y)) return CHART_FOCUS_SWITCH;
  return -1;
}

// The Field view's lines: the band and frequency, the restricted-band notice, the SWR, the word, how to leave.
#define FIELD_WHERE_Y 8
#define FIELD_NOTICE_Y 34
#define FIELD_VALUE_Y ((SCREEN_H - font_big.height) / 2 - 12)
#define FIELD_WORD_Y (FIELD_VALUE_Y + font_big.height + 14)
#define FIELD_HINT_Y (SCREEN_H - 32)

static void field_view(const ui_state_t *ui, field_view_t *v) {
  const tune_t *t = &ui->tune;
  const preset_t *p = &presets[ui->selected < PRESET_COUNT ? ui->selected : 0];
  memset(v, 0, sizeof *v);
  char *q = v->where, *end = v->where + sizeof v->where;
  put(&q, end, p->name);
  if (t->count < 2) { strcpy(v->word, "Sweeping..."); return; }  // SWR_NONE: black, no number
  const unsigned cursor = t->cursor < t->count ? t->cursor : t->count / 2;
  put(&q, end, " ");
  put_khz(&q, end, tune_hz(p->start, p->stop, t->count, cursor));  // to the kHz, as the Chart's cursor line
  const float swr = tune_swr(t->gamma[cursor]);
  v->zone = (uint8_t)swr_zone(swr);
  if (v->zone == SWR_NONE || !format_swr(v->value, sizeof v->value, swr)) {
    v->zone = SWR_NONE;
    v->value[0] = 0;
    strcpy(v->word, "No reading");
    return;
  }
  strcpy(v->word, v->zone == SWR_GOOD ? "GOOD" : v->zone == SWR_CLOSE ? "CLOSE" : "HIGH");
}

static color_t field_paper(uint8_t zone) {
  return zone == SWR_GOOD ? COLOR_GOOD : zone == SWR_CLOSE ? COLOR_OK : zone == SWR_HIGH ? COLOR_POOR : COLOR_BLACK;
}

// One line, centered across, over its own strip of the background (an update repaints just that strip).
static void field_line(int y, int h, const char *text, const font_t *font, uint8_t zone) {
  gfx_fill(0, y, SCREEN_W, h, field_paper(zone));
  if (text[0])
    gfx_text((SCREEN_W - gfx_text_width(text, font)) / 2, y, text, font, zone == SWR_NONE ? COLOR_WHITE : COLOR_BLACK);
}

static void field_whole(const ui_state_t *ui, const field_view_t *v) {
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, field_paper(v->zone));
  field_line(FIELD_WHERE_Y, font_body.height, v->where, &font_body, v->zone);
  const preset_t *p = &presets[ui->selected < PRESET_COUNT ? ui->selected : 0];
  uint32_t low, high;
  if (restricted_overlap(p->start, p->stop, &low, &high))
    field_line(FIELD_NOTICE_Y, font_body.height, "Restricted band: keep it brief", &font_body, v->zone);
  field_line(FIELD_VALUE_Y, font_big.height, v->value, &font_big, v->zone);
  field_line(FIELD_WORD_Y, font_body.height, v->word, &font_body, v->zone);
  field_line(FIELD_HINT_Y, font_body.height, "Tap to go back", &font_body, v->zone);
}

void draw_field(const ui_state_t *ui) {
  field_view(ui, &scratch.field);
  field_whole(ui, &scratch.field);
}

void draw_field_update(const ui_state_t *ui, field_view_t *shown, bool on_lcd) {
  field_view_t v;
  field_view(ui, &v);
  if (!on_lcd || v.zone != shown->zone) field_whole(ui, &v);  // a new color: all of it
  else {
    if (strcmp(v.where, shown->where)) field_line(FIELD_WHERE_Y, font_body.height, v.where, &font_body, v.zone);
    if (strcmp(v.value, shown->value)) field_line(FIELD_VALUE_Y, font_big.height, v.value, &font_big, v.zone);
    if (strcmp(v.word, shown->word)) field_line(FIELD_WORD_Y, font_body.height, v.word, &font_body, v.zone);
  }
  *shown = v;
}

// Antenna Check: the title, a row per band, Back and Again.
#define CHECK_TOP 32
#define CHECK_ROW_H 24

void check_view(const ui_state_t *ui, check_view_t *v) {
  const check_t *c = &ui->check;
  memset(v, 0, sizeof *v);
  v->set = c->set;
  v->count = c->count < CHECK_BANDS_MAX ? c->count : CHECK_BANDS_MAX;
  v->focus = (uint8_t)ui->focus;
  for (unsigned i = 0; i < v->count; i++) {
    check_row_view_t *r = &v->row[i];
    r->focused = ui->focus == i;
    r->state = i < c->at ? CHECK_ROW_DONE : i == c->at ? CHECK_ROW_SWEEPING : CHECK_ROW_WAITING;
    if (r->state != CHECK_ROW_DONE) continue;
    const float best = c->best[i];
    r->hundredths = best < 1.0f ? 0 : best >= 9.995f ? 65535 : (uint16_t)(best * 100.0f + 0.5f);  // 0: no reading
    r->dip = c->dip[i];
  }
}

static void check_row(const check_view_t *v, unsigned i) {
  const check_row_view_t *r = &v->row[i];
  const int y = CHECK_TOP + (int)i * CHECK_ROW_H, ty = y + (CHECK_ROW_H - font_body.height) / 2;
  gfx_fill(0, y, SCREEN_W, CHECK_ROW_H, r->focused ? COLOR_SELECTED : COLOR_BLACK);
  unsigned at[CHECK_BANDS_MAX];
  check_set(v->set, at);
  const bool f = r->focused;
  gfx_text(8, ty, presets[at[i]].name, &font_body, ink(f, COLOR_WHITE));
  if (r->state == CHECK_ROW_WAITING) { gfx_text(72, ty, "...", &font_body, ink(f, COLOR_WHITE)); return; }
  if (r->state == CHECK_ROW_SWEEPING) { gfx_text(72, ty, "Sweeping", &font_body, ink(f, COLOR_WHITE)); return; }
  if (r->hundredths == 0) { gfx_text(72, ty, "No reading", &font_body, ink(f, COLOR_NOTICE)); return; }
  char value[8];
  const float swr = r->hundredths == 65535 ? TUNE_OFF_SCALE : (float)r->hundredths / 100.0f;
  format_swr(value, sizeof value, swr);
  gfx_text(72, ty, value, &font_body, ink(f, zone_color(swr)));
  if (r->dip == CHECK_DIP_BELOW) gfx_text(128, ty, "low: shorten", &font_body, ink(f, COLOR_NOTICE));  // as Tune says it
  if (r->dip == CHECK_DIP_ABOVE) gfx_text(128, ty, "high: lengthen", &font_body, ink(f, COLOR_NOTICE));
}

static void check_buttons(const check_view_t *v) {
  button(0, "Back", v->focus == CHECK_FOCUS_BACK(v->count));
  button(1, "Again", v->focus == CHECK_FOCUS_AGAIN(v->count));
}

void draw_check_view(const check_view_t *before, const check_view_t *now) {
  if (before && (before->set != now->set || before->count != now->count)) before = NULL;
  if (!before) {
    gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
    gfx_text(4, 4, check_set_title(now->set), &font_body, COLOR_WHITE);
  }
  for (unsigned i = 0; i < now->count; i++)
    if (!before || memcmp(&before->row[i], &now->row[i], sizeof now->row[i]) != 0) check_row(now, i);
  if (!before || before->focus != now->focus) check_buttons(now);
}

void draw_check(const ui_state_t *ui) {
  check_view(ui, &scratch.check);
  draw_check_view(NULL, &scratch.check);
}

void draw_check_update(const ui_state_t *ui, check_view_t *shown, bool on_lcd) {
  check_view(ui, &scratch.check);
  draw_check_view(on_lcd ? shown : NULL, &scratch.check);
  *shown = scratch.check;
}

int check_touch_at(unsigned count, int x, int y) {
  if (on_button(0, x, y)) return CHECK_FOCUS_BACK(count);
  if (on_button(1, x, y)) return CHECK_FOCUS_AGAIN(count);
  if (x < 0 || x >= SCREEN_W || y < CHECK_TOP) return -1;
  const unsigned i = (unsigned)(y - CHECK_TOP) / CHECK_ROW_H;
  return i < count ? (int)i : -1;
}

// A test's setup: two option rows and three lines on what to connect. No restricted-band lines: these tests
// sweep with no antenna on (user, 2026-12-14).
#define SETUP_ROW_Y 32
#define SETUP_ROW_H 24

static void setup_row(int row, const char *label, const char *value, bool focused) {
  const int y = SETUP_ROW_Y + row * SETUP_ROW_H, ty = y + (SETUP_ROW_H - font_body.height) / 2;
  gfx_fill(0, y, SCREEN_W, SETUP_ROW_H, focused ? COLOR_SELECTED : COLOR_BLACK);
  gfx_text(8, ty, label, &font_body, ink(focused, COLOR_WHITE));
  gfx_text(92, ty, value, &font_body, ink(focused, COLOR_WHITE));
}

#define SETUP_SAY 9  // lines of notes at most
// `rows` options (1-3); notes under them, the last `warn` of them in red (the rest white).
typedef struct { const char *title, *label[3], *value[3], *say[SETUP_SAY]; unsigned rows, warn; } setup_t;

// A setup's parts: 0 the title, 1-3 the rows, 4 and 5 notes under them (Home's charts), 6 and 7 the buttons,
// from SETUP_LINE_PART one per line of draw_setup's notes.
#define SETUP_LINE_PART 8
static void setup_part_row(int row, const char *label, const char *value, bool focused) {
  if (part_changed(1 + (unsigned)row, sig_num(sig_text(sig_text(SIG_START, label), value), focused)))
    setup_row(row, label, value, focused);
}
// Home's chart setup: a row with - and + at its right end, each a 30-px touch zone (sweep_setup_touch_at).
#define SWEEP_MINUS_X (SCREEN_W - 60)
#define SWEEP_VALUE_X 56  // where a row's value starts: a tap from here to the - opens the number pad
#define SWEEP_PLUS_X (SCREEN_W - 30)
static void sweep_part_row(int row, const char *label, const char *value, bool focused) {
  if (!part_changed(1 + (unsigned)row, sig_num(sig_text(sig_text(SIG_START, label), value), focused))) return;
  // Its own row, the value nearer its label than other setups' (x 56, not 92): "2699.999 MHz" clears the -.
  const int y = SETUP_ROW_Y + row * SETUP_ROW_H, ty = y + (SETUP_ROW_H - font_body.height) / 2;
  gfx_fill(0, y, SCREEN_W, SETUP_ROW_H, focused ? COLOR_SELECTED : COLOR_BLACK);
  gfx_text(8, ty, label, &font_body, ink(focused, COLOR_WHITE));
  gfx_text(SWEEP_VALUE_X, ty, value, &font_body, ink(focused, COLOR_WHITE));
  gfx_text(SWEEP_MINUS_X + (30 - gfx_text_width("-", &font_body)) / 2, ty, "-", &font_body, ink(focused, COLOR_WHITE));
  gfx_text(SWEEP_PLUS_X + (30 - gfx_text_width("+", &font_body)) / 2, ty, "+", &font_body, ink(focused, COLOR_WHITE));
}
static void setup_part_button(int which, const char *label, bool focused) { part_button(6 + (unsigned)which, which, label, focused); }
// A block of notes, `lines` lines from y: true if it's to be drawn (cleared first when kept: what it said
// may be gone).
static bool setup_notes_changed(unsigned part, uint32_t sig, int y, int lines) {
  if (!part_changed(part, sig)) return false;
  if (keep) gfx_fill(0, y, SCREEN_W, lines * LINE_H, COLOR_BLACK);
  return true;
}

static void draw_setup(const setup_t *s, unsigned focus) {
  clear_screen();
  title(s->title);
  for (unsigned r = 0; r < 3; r++)
    if (r < s->rows) setup_part_row((int)r, s->label[r], s->value[r], focus == r);
    else block_changed(1 + r, SIG_START, SETUP_ROW_Y + (int)r * SETUP_ROW_H, SETUP_ROW_H);  // gone: cleared
  // The notes, 12 below the last row down to the buttons, a line at a time (the whole block at once would
  // flash): an empty line clears what was there. The first line also clears the gap above it, so nothing
  // is left behind when rows come and go.
  const int y0 = SETUP_ROW_Y + (int)s->rows * SETUP_ROW_H + 12, lines = (SCREEN_H - 48 - y0) / LINE_H;
  unsigned said = 0;
  while (said < SETUP_SAY && s->say[said]) said++;
  for (int l = 0; l < lines && SETUP_LINE_PART + l < PARTS; l++) {
    const char *text = (unsigned)l < said ? s->say[l] : "";
    const color_t color = (unsigned)l + s->warn >= said ? COLOR_POOR : COLOR_WHITE;
    const int y = y0 + l * LINE_H, top = l ? y : y - 12;
    if (block_changed(SETUP_LINE_PART + (unsigned)l, sig_num(sig_num(sig_text(SIG_START, text), color), (uint32_t)y),
                      top, y + LINE_H - top) && *text)
      gfx_text(4, y, text, &font_body, color);
  }
  setup_part_button(0, "Back", focus == SETUP_FOCUS_BACK);
  setup_part_button(1, "Start", focus == SETUP_FOCUS_START);
}

int setup_touch_at(int x, int y) {
  if (on_button(0, x, y)) return SETUP_FOCUS_BACK;
  if (on_button(1, x, y)) return SETUP_FOCUS_START;
  if (x < 0 || x >= SCREEN_W || y < SETUP_ROW_Y || y >= SETUP_ROW_Y + 3 * SETUP_ROW_H) return -1;
  return SETUP_FOCUS_FIRST + (y - SETUP_ROW_Y) / SETUP_ROW_H;
}

// Home's charts' setup: three rows, then what's special about the range: harmonics, a restricted band.
void draw_sweep_setup(const ui_state_t *ui) {
  const sweep_t *s = &ui->sweep;
  char start[16], stop[16], step[16];
  format_hz(start, sizeof start, s->start);
  format_hz(stop, sizeof stop, s->stop);
  format_hz(step, sizeof step, sweep_step_hz(s->step));
  clear_screen();
  title("Chart: any range");
  sweep_part_row(SWEEP_START, "Start", start, ui->focus == SWEEP_START);
  sweep_part_row(SWEEP_STOP, "Stop", stop, ui->focus == SWEEP_STOP);
  sweep_part_row(SWEEP_STEP, "Step", step, ui->focus == SWEEP_STEP);
  const int below = SETUP_ROW_Y + 3 * SETUP_ROW_H + 8;
  uint32_t low = 0, high = 0;
  const bool restricted = restricted_overlap(s->start, s->stop, &low, &high);
  if (setup_notes_changed(4, sig_num(SIG_START, sweep_harmonics(s)), below, 2) && sweep_harmonics(s)) {
    gfx_text(4, below, "Above 300 MHz it measures on", &font_body, COLOR_NOTICE);
    gfx_text(4, below + LINE_H, "harmonics: weaker, noisier", &font_body, COLOR_NOTICE);
  }
  if (setup_notes_changed(5, sig_num(sig_num(SIG_START, restricted ? low : 0), restricted ? high : 0), below + 2 * LINE_H + 8, 3))
    restricted_notice(below + 2 * LINE_H + 8, s->start, s->stop);
  setup_part_button(0, "Back", ui->focus == SWEEP_FOCUS_BACK);
  setup_part_button(1, "Chart", ui->focus == SWEEP_FOCUS_CHART);
}

int sweep_setup_touch_at(int x, int y, int *by) {
  *by = 0;
  if (on_button(0, x, y)) return SWEEP_FOCUS_BACK;
  if (on_button(1, x, y)) return SWEEP_FOCUS_CHART;
  if (x < 0 || x >= SCREEN_W || y < SETUP_ROW_Y || y >= SETUP_ROW_Y + 3 * SETUP_ROW_H) return -1;
  if (x >= SWEEP_PLUS_X) *by = 1;
  else if (x >= SWEEP_MINUS_X) *by = -1;
  else if (x >= SWEEP_VALUE_X - 4) *by = SWEEP_TAP_VALUE;
  return (y - SETUP_ROW_Y) / SETUP_ROW_H;
}

// The number pad: what it sets, now and typed, why OK was refused, then 3 x 4 keys and Cancel, OK. Parts: 0 the
// title, 1 now, 2 typed, 3 why, 4-15 the keys, 16-17 Cancel and OK.
#define KEY_W 72
#define KEY_H 36
#define KEY_X(i) (8 + (int)((i) % 3) * (KEY_W + 4))
#define KEY_Y(i) (112 + (int)((i) / 3) * (KEY_H + 4))
void draw_keypad(const ui_state_t *ui) {
  const bool start = ui->pad_for == SWEEP_START;
  char line[32], *p = line, *end = line + sizeof line, hz[16];
  clear_screen();
  title(start ? "Start (MHz)" : "Stop (MHz)");
  format_hz(hz, sizeof hz, start ? ui->sweep.start : ui->sweep.stop);
  put(&p, end, "Now ");
  put(&p, end, hz);
  if (block_changed(1, sig_text(SIG_START, line), 32, LINE_H)) gfx_text(8, 32, line, &font_body, COLOR_BAND);
  p = line;
  put(&p, end, ui->pad);
  put(&p, end, ui->pad[0] ? " MHz" : "MHz");
  if (part_changed(2, sig_text(SIG_START, line))) {
    gfx_fill(4, 56, SCREEN_W - 8, 28, COLOR_BUTTON);
    gfx_text(10, 56 + (28 - font_body.height) / 2, line, &font_body, ui->pad[0] ? COLOR_WHITE : COLOR_BAND);
  }
  const char *why = ui->pad_says == SWEEP_PAD_EMPTY ? "Type a frequency"
                    : ui->pad_says == SWEEP_PAD_RANGE ? "600 Hz to 2700 MHz only"
                    : ui->pad_says == SWEEP_PAD_ORDER ? (start ? "Must be under Stop" : "Must be over Start") : "";
  if (block_changed(3, sig_text(SIG_START, why), 88, LINE_H)) gfx_text(8, 88, why, &font_body, COLOR_POOR);
  for (unsigned i = 0; i < 12; i++) {
    const char label[2] = {KEYPAD_CHARS[i], 0};
    const char *text = label[0] == '<' ? "Del" : label;
    const bool lit = ui->focus == i;
    if (!part_changed(4 + i, sig_num(sig_text(SIG_START, text), lit))) continue;
    gfx_fill(KEY_X(i), KEY_Y(i), KEY_W, KEY_H, lit ? COLOR_SELECTED : COLOR_BUTTON);
    gfx_text(KEY_X(i) + (KEY_W - gfx_text_width(text, &font_body)) / 2, KEY_Y(i) + (KEY_H - font_body.height) / 2,
             text, &font_body, ink(lit, COLOR_WHITE));
  }
  part_button(16, 0, "Cancel", ui->focus == KEYPAD_CANCEL);
  part_button(17, 1, "OK", ui->focus == KEYPAD_OK);
}

int keypad_key_at(int x, int y) {
  if (on_button(0, x, y)) return KEYPAD_CANCEL;
  if (on_button(1, x, y)) return KEYPAD_OK;
  for (int i = 0; i < 12; i++)
    if (x >= KEY_X(i) && x < KEY_X(i) + KEY_W && y >= KEY_Y(i) && y < KEY_Y(i) + KEY_H) return i;
  return -1;
}

static void put_ohms(char **p, char *end, unsigned ratio, unsigned i) {
  put_uint(p, end, transformer_resistor(ratio, i), 1);
  put(p, end, " ohm");
}

static const char *const balun_whats[BALUN_WHATS] = {"Transformer", "Choke", "Loss direct", "Loss back to back"};

// The wiring for each test (the app's Balun tab hints, shortened), then for PORT 2's the THRU lines.
static const char *const balun_say[BALUN_WHATS][6] = {
  {"Take the antenna wire off", "and put the resistor on its", "output; input to PORT 1."},
  {"Antenna off. Short wires:", "input's two terminals joined,", "to PORT 1's center pin;", "output's two joined, to",
   "PORT 2's center pin;", "PORT 1 and 2 shells joined."},
  {"Antenna off. Input to", "PORT 1, output to PORT 2.", "For 50-ohm things: a 1:1", "balun, a cable, a filter."},
  {"Antenna off. Two identical", "transformers, high sides", "joined with short wires;", "one to PORT 1, one to PORT 2."},
};
static const char *const thru_say[] = {"No THRU calibration: numbers", "could be far off. Calibrate", "HF with step 4 (THRU)."};

void draw_transformer_setup(const ui_state_t *ui) {
  const transformer_t *t = &ui->transformer;
  const unsigned what = t->what < BALUN_WHATS ? t->what : BALUN_TRANSFORMER;
  char value[24], *p = value;
  put_ohms(&p, value + sizeof value, t->ratio, t->resistor);
  if (t->resistor == 0) put(&p, value + sizeof value, ", ideal");
  setup_t s = {.title = "Test balun", .label = {"What", "Ratio", "Resistor"},
               .value = {balun_whats[what], transformer_ratio_name(t->ratio), value},
               .rows = what == BALUN_TRANSFORMER ? 3 : 1};
  unsigned n = 0;
  for (unsigned l = 0; l < 6 && balun_say[what][l]; l++) s.say[n++] = balun_say[what][l];
  if (what != BALUN_TRANSFORMER && !t->thru) {  // the transformer reads PORT 1 only: no THRU needed
    for (unsigned l = 0; l < 3; l++) s.say[n++] = thru_say[l];
    s.warn = 3;
  }
  draw_setup(&s, ui->focus);
}

// The result: two columns of five bands, a summary above, the app's notes below.
#define RESULT_TOP 56
#define RESULT_ROW_H 24
#define RESULT_COL_W 120
#define MATCHED_HUNDREDTHS 200  // the app's MATCHED: SWR 2 or under

void transformer_view(const ui_state_t *ui, transformer_view_t *v) {
  const transformer_t *t = &ui->transformer;
  memset(v, 0, sizeof *v);
  v->what = t->what < BALUN_WHATS ? t->what : BALUN_TRANSFORMER;
  v->ratio = t->ratio;
  v->resistor = t->resistor;
  v->thru = t->thru;
  v->state = !t->swept ? TRANSFORMER_WAITING : t->nothing ? TRANSFORMER_NOTHING : TRANSFORMER_READ;
  if (!t->swept) return;
  if (v->what != BALUN_TRANSFORMER) {
    memcpy(v->value, t->value, sizeof v->value);
    memcpy(v->grade, t->grade, sizeof v->grade);
    v->good = v->what == BALUN_CHOKE ? 0 : 255;  // choke: a count; loss: the band with the most (255: none clean)
    for (unsigned b = 0; b < TRANSFORMER_BANDS; b++) {
      if (v->what == BALUN_CHOKE) v->good += t->grade[b] >= CHOKE_GOOD;  // good, plenty, beyond
      else if (t->grade[b] == LOSS_LOSS && (v->good == 255 || t->value[b] > t->value[v->good])) v->good = (uint8_t)b;
    }
    return;
  }
  for (unsigned b = 0; b < TRANSFORMER_BANDS; b++) {
    v->swr[b] = t->swr[b];
    v->good += t->swr[b] != TRANSFORMER_SWR_NONE && t->swr[b] <= MATCHED_HUNDREDTHS;
  }
}

static void transformer_cell(const transformer_view_t *v, unsigned b) {
  const int x = (int)(b / 5) * RESULT_COL_W, y = RESULT_TOP + (int)(b % 5) * RESULT_ROW_H;
  const int ty = y + (RESULT_ROW_H - font_body.height) / 2;
  gfx_fill(x, y, RESULT_COL_W, RESULT_ROW_H, COLOR_BLACK);
  gfx_text(x + 8, ty, transformer_band(b), &font_body, COLOR_WHITE);
  if (v->state == TRANSFORMER_WAITING) return;
  const uint16_t h = v->swr[b];
  if (h == TRANSFORMER_SWR_NONE) { gfx_text(x + 64, ty, "--", &font_body, COLOR_NOTICE); return; }
  char value[8];
  format_swr(value, sizeof value, h == TRANSFORMER_SWR_OVER ? TUNE_OFF_SCALE : (float)h / 100.0f);
  gfx_text(x + 64, ty, value, &font_body, h <= MATCHED_HUNDREDTHS ? COLOR_GOOD : COLOR_POOR);
}

static void transformer_summary(const transformer_view_t *v) {
  char line[32], *p = line, *end = line + sizeof line;
  gfx_fill(0, 28, SCREEN_W, LINE_H, COLOR_BLACK);
  if (v->state == TRANSFORMER_WAITING) { gfx_text(4, 28, "Sweeping", &font_body, COLOR_WHITE); return; }
  if (v->state == TRANSFORMER_NOTHING) { gfx_text(4, 28, "Nothing on the output?", &font_body, COLOR_NOTICE); return; }
  put(&p, end, "SWR 2 or under: ");
  put_uint(&p, end, v->good, 1);
  put(&p, end, " of ");
  put_uint(&p, end, TRANSFORMER_BANDS, 1);
  gfx_text(4, 28, line, &font_body, COLOR_WHITE);
}

// The choke and loss results: one band a line, its value and (choke) its rating; a summary, or the THRU line.
#define PORT2_TOP 52
static const char *const choke_words[] = {"", "none", "weak", "fair", "good", "plenty", "beyond"};
static const color_t choke_colors[] = {COLOR_WHITE, COLOR_POOR, COLOR_POOR, COLOR_OK, COLOR_GOOD, COLOR_GOOD, COLOR_GOOD};

static void put_hundredths(char **p, char *end, int16_t v) {  // v > 0: "0.50"
  put_tenths(p, end, (uint32_t)v, 2);
}

static void port2_row(const transformer_view_t *v, unsigned b) {
  const int y = PORT2_TOP + (int)b * LINE_H;
  gfx_fill(0, y, SCREEN_W, LINE_H, COLOR_BLACK);
  gfx_text(8, y, transformer_band(b), &font_body, COLOR_WHITE);
  if (v->state == TRANSFORMER_WAITING) return;
  char text[16], *p = text, *end = text + sizeof text;
  color_t color = COLOR_WHITE;
  const uint8_t g = v->grade[b];
  const int16_t value = v->value[b];
  if (v->what == BALUN_CHOKE) {
    if (g == CHOKE_NO_READING) put(&p, end, "--");
    else if (g == CHOKE_BENEATH) put(&p, end, "under 12");
    else if (g == CHOKE_BEYOND) put(&p, end, "over 10k");
    else {
      put(&p, end, value < 0 ? "R -" : "R ");
      put_uint(&p, end, (uint32_t)(value < 0 ? -value : value), 1);
    }
    if (g < sizeof choke_words / sizeof choke_words[0] && g != CHOKE_NO_READING)
      gfx_text(160, y, choke_words[g], &font_body, choke_colors[g]);
  } else {
    if (g == LOSS_NO_READING) put(&p, end, "--");
    else if (g == LOSS_GAIN) { put(&p, end, "gain?"); color = COLOR_POOR; }
    else if (g == LOSS_BEYOND) put(&p, end, v->what == BALUN_LOSS_PAIR ? "over 20" : "over 40");
    else if (value <= 0) put(&p, end, "~0");
    else { put_hundredths(&p, end, value); put(&p, end, " dB"); }
  }
  gfx_text(64, y, text, &font_body, color);
}

static void port2_summary(const transformer_view_t *v) {
  char line[40], *p = line, *end = line + sizeof line;
  gfx_fill(0, 28, SCREEN_W, LINE_H, COLOR_BLACK);
  if (v->state == TRANSFORMER_NOTHING) { gfx_text(4, 28, "Nothing at PORT 2? Check wiring", &font_body, COLOR_NOTICE); return; }
  if (!v->thru) { gfx_text(4, 28, "No THRU cal: may be far off", &font_body, COLOR_POOR); return; }
  if (v->state == TRANSFORMER_WAITING) { gfx_text(4, 28, "Sweeping", &font_body, COLOR_WHITE); return; }
  if (v->what == BALUN_CHOKE) {
    put(&p, end, "Good or better: ");
    put_uint(&p, end, v->good, 1);
    put(&p, end, " of ");
    put_uint(&p, end, TRANSFORMER_BANDS, 1);
  } else if (v->good == 255) {
    put(&p, end, "No band read cleanly");
  } else {
    put(&p, end, "Most ");
    if (v->value[v->good] > 0) put_hundredths(&p, end, v->value[v->good]);
    else put(&p, end, "0.00");
    put(&p, end, v->what == BALUN_LOSS_PAIR ? " dB each on " : " dB on ");
    put(&p, end, transformer_band(v->good));
  }
  gfx_text(4, 28, line, &font_body, COLOR_WHITE);
}

static void draw_port2_view(const transformer_view_t *before, const transformer_view_t *now) {
  if (!before) {
    gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
    gfx_text(4, 4, balun_whats[now->what], &font_body, COLOR_WHITE);
    button(0, "Back", true);
  }
  if (!before || before->state != now->state || before->good != now->good || before->thru != now->thru ||
      (now->what != BALUN_CHOKE && now->good != 255 && before->value[now->good] != now->value[now->good]))
    port2_summary(now);
  for (unsigned b = 0; b < TRANSFORMER_BANDS; b++)
    if (!before || before->value[b] != now->value[b] || before->grade[b] != now->grade[b] || before->state != now->state)
      port2_row(now, b);
}

void draw_transformer_view(const transformer_view_t *before, const transformer_view_t *now) {
  if (before && (before->what != now->what || before->ratio != now->ratio || before->resistor != now->resistor)) before = NULL;
  if (now->what != BALUN_TRANSFORMER) { draw_port2_view(before, now); return; }
  if (!before) {
    char title[32], *p = title, *end = title + sizeof title;
    gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
    put(&p, end, transformer_ratio_name(now->ratio));
    put(&p, end, ", ");
    put_ohms(&p, end, now->ratio, now->resistor);
    gfx_text(4, 4, title, &font_body, COLOR_WHITE);
    const unsigned n = transformer_ratio(now->ratio), ohms = transformer_resistor(now->ratio, now->resistor);
    const float ideal = transformer_ideal_swr(n, ohms);
    int y = RESULT_TOP + 5 * RESULT_ROW_H + 8;
    if (ideal >= 1.005f) {  // shows as 1.01 or more (the app's rule)
      char note[32], swr[8];
      p = note;
      end = note + sizeof note;
      format_swr(swr, sizeof swr, ideal);
      put(&p, end, "A perfect one reads ");
      put(&p, end, swr);
      gfx_text(4, y, note, &font_body, COLOR_NOTICE);
      y += LINE_H;
    }
    // About 2 pF at 28 MHz is 2.8 kilohms: at this many ohms the leads matter as much as the resistor on 10 m.
    if (ohms >= 1000) gfx_text(4, y, "Keep the resistor's leads short", &font_body, COLOR_NOTICE);
    button(0, "Back", true);
  }
  if (!before || before->state != now->state || before->good != now->good) transformer_summary(now);
  for (unsigned b = 0; b < TRANSFORMER_BANDS; b++)
    if (!before || before->swr[b] != now->swr[b] || before->state != now->state) transformer_cell(now, b);
}

void draw_transformer(const ui_state_t *ui) {
  transformer_view(ui, &scratch.transformer);
  draw_transformer_view(NULL, &scratch.transformer);
}

void draw_transformer_update(const ui_state_t *ui, transformer_view_t *shown, bool on_lcd) {
  transformer_view(ui, &scratch.transformer);
  draw_transformer_view(on_lcd ? shown : NULL, &scratch.transformer);
  *shown = scratch.transformer;
}

bool transformer_back_at(int x, int y) { return on_button(0, x, y); }

// The cable check's setup and result.
static void put_tenths(char **p, char *end, uint32_t tenths, int places) {  // 1234, 2 places: "12.34"
  uint32_t scale = places == 2 ? 100 : 10;
  put_uint(p, end, tenths / scale, 1);
  put(p, end, ".");
  put_uint(p, end, tenths % scale, places);
}

void draw_cable_setup(const ui_state_t *ui) {
  const cable_t *c = &ui->cable;
  char coax[24], longest[12], *p = coax;
  put(&p, coax + sizeof coax, cable_coax(c->coax));
  put(&p, coax + sizeof coax, " ");
  put_tenths(&p, coax + sizeof coax, cable_vf(c->coax), 2);
  p = longest;
  put_uint(&p, longest + sizeof longest, cable_longest_ft(c->longest), 1);
  put(&p, longest + sizeof longest, " ft");
  const setup_t s = {.title = "Cable check", .label = {"Coax", "Longest"}, .value = {coax, longest},
                     .say = {"Take the antenna off the", "cable; leave its far end", "open or shorted."}, .rows = 2};
  draw_setup(&s, ui->focus);
}

static void cable_view(const ui_state_t *ui, cable_view_t *v) {
  const cable_t *c = &ui->cable;
  memset(v, 0, sizeof *v);
  v->coax = c->coax;
  v->longest = c->longest;
  v->swept = c->swept;
  v->focus = (uint8_t)ui->focus;
  for (unsigned i = 0; i < 4; i++) v->loss[i] = CABLE_LOSS_NONE;  // none until measured (was 0.00 dB)
  if (!c->swept) return;
  v->end = c->end;
  v->rough = c->rough && (c->end == CABLE_OPEN || c->end == CABLE_SHORT);
  v->length_mm = c->end == CABLE_OPEN || c->end == CABLE_SHORT ? c->length_mm : 0;
  for (unsigned i = 0; i < 4; i++) v->loss[i] = c->end == CABLE_NO_READING ? CABLE_LOSS_NONE : c->loss[i];
}

#define CABLE_LOSS_Y 152

static void cable_line(int y, const char *text, color_t color) {
  gfx_fill(0, y, SCREEN_W, LINE_H, COLOR_BLACK);
  if (text) gfx_text(4, y, text, &font_body, color);
}

static void cable_summary(const cable_view_t *v) {
  const char *first = "Sweeping", *second = NULL;
  color_t color = COLOR_WHITE;
  if (v->swept) switch (v->end) {
    case CABLE_OPEN:    first = "Far end: open"; break;
    case CABLE_SHORT:   first = "Far end: short"; break;
    case CABLE_NO_ECHO: first = "No echo from the far end"; second = "Leave it open or short it"; color = COLOR_NOTICE; break;
    case CABLE_TOO_LONG: first = "Couldn't measure:"; color = COLOR_NOTICE; break;
    default:            first = "No reading"; color = COLOR_NOTICE;
  }
  char longer[24], *p = longer;
  if (v->swept && v->end == CABLE_TOO_LONG) {
    put(&p, longer + sizeof longer, "longer than ");
    put_uint(&p, longer + sizeof longer, cable_longest_ft(v->longest), 1);
    put(&p, longer + sizeof longer, " ft?");
    second = longer;
  }
  cable_line(28, first, color);
  if (second) gfx_text(4, 52, second, &font_body, color);  // where the length goes: cable_length clears it
}

static void cable_length(const cable_view_t *v) {
  gfx_fill(0, 52, SCREEN_W, 74, COLOR_BLACK);  // the big number and the meters under it
  if (!v->length_mm) return;
  char feet[12], meters[16], *p = feet;
  put_tenths(&p, feet + sizeof feet, (uint32_t)(((uint64_t)v->length_mm * 100u + 1524u) / 3048u), 1);
  gfx_text(4, 52, feet, &font_big, COLOR_WHITE);
  gfx_text(4 + gfx_text_width(feet, &font_big) + 6, 52 + font_big.height - font_body.height, "ft", &font_body, COLOR_WHITE);
  p = meters;
  put_tenths(&p, meters + sizeof meters, (v->length_mm + 5u) / 10u, 2);
  put(&p, meters + sizeof meters, " m");
  gfx_text(4, 102, meters, &font_body, COLOR_WHITE);
}

static void cable_loss(const cable_view_t *v, unsigned i) {
  const int y = CABLE_LOSS_Y + (int)i * LINE_H;
  gfx_fill(0, y, SCREEN_W, LINE_H, COLOR_BLACK);
  if (v->loss[i] == CABLE_LOSS_NONE) return;
  char mhz[8], db[16], *p = mhz;
  put_uint(&p, mhz + sizeof mhz, cable_loss_hz(i) / 1000000u, 1);
  put(&p, mhz + sizeof mhz, " MHz");
  p = db;
  put_tenths(&p, db + sizeof db, v->loss[i], 2);
  put(&p, db + sizeof db, " dB");
  gfx_text(12, y, mhz, &font_body, COLOR_WHITE);
  gfx_text(96, y, db, &font_body, COLOR_WHITE);
}

static bool any_loss(const cable_view_t *v) {
  for (unsigned i = 0; i < 4; i++) if (v->loss[i] != CABLE_LOSS_NONE) return true;
  return false;
}

static void cable_buttons(unsigned focus, bool echoes) {
  button(0, "Back", focus == CABLE_FOCUS_BACK);
  button(1, echoes ? "Length" : "Echoes", focus == CABLE_FOCUS_SWITCH);
}

static void draw_cable_view(const cable_view_t *before, const cable_view_t *now) {
  if (before && (before->coax != now->coax || before->longest != now->longest)) before = NULL;
  if (before && before->focus != now->focus) cable_buttons(now->focus, false);
  if (!before) {
    char title[32], *p = title, *end = title + sizeof title;
    gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
    put(&p, end, cable_coax(now->coax));
    put(&p, end, ", VF ");
    put_tenths(&p, end, cable_vf(now->coax), 2);
    gfx_text(4, 4, title, &font_body, COLOR_WHITE);
    // A longer cable aliases into a short, clean-looking one: the limit stays on screen (the app's last line).
    char limit[16];
    p = limit;
    end = limit + sizeof limit;
    put(&p, end, "max ");  // review 2026-12-16: "to 50 ft" alone was unclear
    put_uint(&p, end, cable_longest_ft(now->longest), 1);
    put(&p, end, " ft");
    gfx_text(SCREEN_W - 4 - gfx_text_width(limit, &font_body), 4, limit, &font_body, COLOR_NOTICE);
    cable_buttons(now->focus, false);
  }
  const bool summary = !before || before->swept != now->swept || before->end != now->end;
  if (summary || before->length_mm != now->length_mm) { cable_length(now); cable_summary(now); }  // that order
  if (!before || any_loss(before) != any_loss(now))
    cable_line(CABLE_LOSS_Y - LINE_H, any_loss(now) ? "Loss, one way:" : NULL, COLOR_WHITE);
  for (unsigned i = 0; i < 4; i++)
    if (!before || before->loss[i] != now->loss[i]) cable_loss(now, i);
  if (!before || before->rough != now->rough)
    cable_line(CABLE_LOSS_Y + 4 * LINE_H + 6, now->rough ? "Rough: not a clean open/short" : NULL, COLOR_NOTICE);
}

// The echo view: echo level against distance, one pixel column per distance, and the biggest echoes.
#define ECHO_X 34
#define ECHO_TOP 30
#define ECHO_LIST_Y 160

static void echo_view(const ui_state_t *ui, echo_view_t *v) {
  const cable_t *c = &ui->cable;
  memset(v, 0, sizeof *v);
  v->coax = c->coax;
  v->longest = c->longest;
  v->focus = (uint8_t)ui->focus;
  v->state = !c->swept ? ECHO_SWEEPING : c->end == CABLE_NO_READING ? ECHO_NO_READING : ECHO_READ;
  for (unsigned i = 0; i < ECHO_COLUMNS; i++) v->plot[i] = ECHO_PLOT_H;  // nothing above -60 dB
  if (v->state != ECHO_READ) return;
  const uint32_t end_mm = c->end == CABLE_OPEN || c->end == CABLE_SHORT ? c->length_mm : 0;
  v->echoes = (uint8_t)cable_echoes((const float (*)[2])ui->tune.gamma, ui->tune.count, CABLE_START,
                                    cable_stop(c->coax, c->longest), cable_vf(c->coax),
                                    cable_longest_ft(c->longest), end_mm, v->plot, v->echo);
}

static bool listed(const echo_view_t *v, unsigned column) {
  for (unsigned i = 0; i < v->echoes; i++) if (v->echo[i].column == column) return true;
  return false;
}

static void echo_column(const echo_view_t *v, unsigned col) {
  const int x = ECHO_X + (int)col;
  gfx_fill(x, ECHO_TOP, 1, ECHO_PLOT_H + 1, COLOR_BLACK);
  for (int db = 20; db < 60; db += 20) gfx_fill(x, ECHO_TOP + db * ECHO_PLOT_H / 60, 1, 1, COLOR_GRID);  // -20, -40
  if (v->plot[col] < ECHO_PLOT_H)
    gfx_fill(x, ECHO_TOP + v->plot[col], 1, ECHO_PLOT_H + 1 - v->plot[col], listed(v, col) ? COLOR_NOTICE : COLOR_BAND);
}

static const char *const echo_labels[] = {"near end", "partway", "far end"};

static void echo_line(const echo_view_t *v, unsigned i) {
  const int y = ECHO_LIST_Y + (int)i * LINE_H;
  gfx_fill(0, y, SCREEN_W, LINE_H, COLOR_BLACK);
  if (i == 0 && v->state != ECHO_READ) {
    gfx_text(4, y, v->state == ECHO_SWEEPING ? "Sweeping" : "No reading", &font_body,
             v->state == ECHO_SWEEPING ? COLOR_WHITE : COLOR_NOTICE);
    return;
  }
  if (i >= v->echoes) return;
  const echo_t *e = &v->echo[i];
  char where[16], level[16], *p = where;
  put_tenths(&p, where + sizeof where, cable_column_tenths_ft(e->column, cable_longest_ft(v->longest)), 1);
  put(&p, where + sizeof where, " ft");
  p = level;
  const int t = e->tenths_db;
  if (t < 0) put(&p, level + sizeof level, "-");
  put_tenths(&p, level + sizeof level, (uint32_t)(t < 0 ? -t : t), 1);
  put(&p, level + sizeof level, " dB");
  gfx_text(4, y, where, &font_body, COLOR_WHITE);
  gfx_text(84, y, level, &font_body, COLOR_WHITE);
  gfx_text(160, y, echo_labels[e->label < 3 ? e->label : 1], &font_body, COLOR_NOTICE);
}

static void draw_echo_view(const echo_view_t *before, const echo_view_t *now) {
  if (before && (before->coax != now->coax || before->longest != now->longest)) before = NULL;
  if (!before) {
    char res[20], axis[16], *p = res;
    gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
    gfx_text(4, 4, "Echoes, dB", &font_body, COLOR_WHITE);  // the unit of the 0 and -60 below
    const uint32_t stop = cable_stop(now->coax, now->longest);
    put(&p, res + sizeof res, "Resolution ");  // the app's word (fault.py): echoes closer merge
    put_tenths(&p, res + sizeof res, cable_resolution_tenths_ft(CABLE_START, stop, cable_vf(now->coax)), 1);
    put(&p, res + sizeof res, " ft");
    gfx_text(SCREEN_W - 4 - gfx_text_width(res, &font_body), 4, res, &font_body, COLOR_WHITE);
    gfx_text(4, ECHO_TOP - 4, "0", &font_body, COLOR_WHITE);
    gfx_text(2, ECHO_TOP + ECHO_PLOT_H - 18, "-60", &font_body, COLOR_WHITE);
    p = axis;
    put(&p, axis + sizeof axis, "to ");
    put_uint(&p, axis + sizeof axis, cable_longest_ft(now->longest), 1);
    put(&p, axis + sizeof axis, " ft");
    gfx_text(ECHO_X, ECHO_TOP + ECHO_PLOT_H + 4, "0 ft", &font_body, COLOR_WHITE);
    gfx_text(ECHO_X + ECHO_COLUMNS - gfx_text_width(axis, &font_body), ECHO_TOP + ECHO_PLOT_H + 4, axis, &font_body,
             COLOR_NOTICE);
  }
  if (!before || before->focus != now->focus) cable_buttons(now->focus, true);
  for (unsigned col = 0; col < ECHO_COLUMNS; col++)
    if (!before || before->plot[col] != now->plot[col] || listed(before, col) != listed(now, col)) echo_column(now, col);
  for (unsigned i = 0; i < ECHO_MOST; i++)
    if (!before || before->state != now->state || before->echoes != now->echoes ||
        memcmp(&before->echo[i], &now->echo[i], sizeof now->echo[i]) != 0) echo_line(now, i);
}

void draw_cable(const ui_state_t *ui) {
  if (ui->cable.echoes) { echo_view(ui, &scratch.echo); draw_echo_view(NULL, &scratch.echo); }
  else { cable_view(ui, &scratch.cable); draw_cable_view(NULL, &scratch.cable); }
}

void draw_cable_update(const ui_state_t *ui, cable_shown_t *shown, bool on_lcd) {
  const bool same = on_lcd && shown->echoes == ui->cable.echoes;
  if (ui->cable.echoes) {
    echo_view(ui, &scratch.echo);
    draw_echo_view(same ? &shown->view.echo : NULL, &scratch.echo);
    shown->view.echo = scratch.echo;
  } else {
    cable_view(ui, &scratch.cable);
    draw_cable_view(same ? &shown->view.length : NULL, &scratch.cable);
    shown->view.length = scratch.cable;
  }
  shown->echoes = ui->cable.echoes;
}

int cable_button_at(int x, int y) {
  return on_button(0, x, y) ? CABLE_FOCUS_BACK : on_button(1, x, y) ? CABLE_FOCUS_SWITCH : -1;
}
