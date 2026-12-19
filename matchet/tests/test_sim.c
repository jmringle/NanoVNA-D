/*
 * Matchet's screens in the PC simulator (docs: Radio repo, matchet/docs/plans/handheld-ui.md, seam 1):
 *   make -C matchet sim-test
 * What's drawn for a given state; text must not overlap other text or run off the 240 x 320 screen.
 */
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../tables.h"

#define TITLE_ROWS 28  // screens.c TITLE_H

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static const sim_text_t *find_text(const char *s) {
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, s) == 0) return &sim_texts()[i];
  return NULL;
}

static void the_checker_catches_overlap_and_text_off_the_screen(void) {
  char why[160];
  sim_clear();
  gfx_text(10, 10, "apart", &font_body, COLOR_WHITE);
  gfx_text(10, 40, "apart too", &font_body, COLOR_WHITE);
  CHECK(sim_check(why, sizeof why), "separate texts pass: %s", why);
  gfx_text(14, 14, "on top", &font_body, COLOR_WHITE);  // lands on "apart"
  CHECK(!sim_check(why, sizeof why) && strstr(why, "overlap"), "overlap caught: %s", why);
  sim_clear();
  gfx_text(230, 10, "too long", &font_body, COLOR_WHITE);  // runs past x 240
  CHECK(!sim_check(why, sizeof why) && strstr(why, "off the screen"), "off the screen caught: %s", why);
  sim_clear();
  gfx_text(10, 315, "low", &font_body, COLOR_WHITE);  // runs past y 320
  CHECK(!sim_check(why, sizeof why) && strstr(why, "off the screen"), "off the bottom caught: %s", why);
}

static void text_is_drawn_in_its_color(void) {
  sim_clear();
  int w = gfx_text(0, 0, "I", &font_body, COLOR_WHITE);
  int lit = 0;
  for (int y = 0; y < font_body.height; y++)
    for (int x = 0; x < w; x++) lit += sim_pixel(x, y) == COLOR_WHITE;
  CHECK(w > 0 && lit > 0, "an I has white pixels (width %d, lit %d)", w, lit);
  CHECK(sim_pixel(100, 100) == COLOR_BLACK, "the rest stays black");
}

// Atkinson Hyperlegible Regular at 16 px, widths from the font file (Pillow 13.0 getlength, 2026-12-14):
// m 13, i 4, a space 4, 0 10; a line is 21 px (16 above the baseline, 5 below).
static void glyphs_keep_their_widths(void) {
  CHECK(gfx_text_width("m", &font_body) == 13, "m is 13 wide, got %d", gfx_text_width("m", &font_body));
  CHECK(gfx_text_width("i", &font_body) == 4, "i is 4 wide, got %d", gfx_text_width("i", &font_body));
  CHECK(gfx_text_width(" ", &font_body) == 4, "a space is 4 wide, got %d", gfx_text_width(" ", &font_body));
  CHECK(gfx_text_width("0", &font_body) == 10, "0 is 10 wide, got %d", gfx_text_width("0", &font_body));
  CHECK(font_body.height == 21, "a line is 21 px, got %d", font_body.height);
}

// User 2026-12-17: a command line's look. The selection is neon green with black text on it (inverse video:
// white on neon green is unreadable); the other buttons are dark green with white text.
static unsigned pixels_in(const sim_text_t *t, color_t c) {
  unsigned n = 0;
  for (int y = t->y; y < t->y + t->h; y++) for (int x = t->x; x < t->x + t->w; x++) n += sim_pixel(x, y) == c;
  return n;
}

static void the_selection_is_neon_green_with_black_text(void) {
  CHECK(COLOR_SELECTED == COLOR_RGB565(57, 255, 20), "the selection is neon green (#39ff14)");
  CHECK(COLOR_BUTTON == COLOR_RGB565(0, 72, 0), "a button is dark green");
  CHECK(COLOR_BAND == COLOR_RGB565(34, 211, 238), "the charts' band edges and labels are cyan, as in the app (no blue)");
  static const char *const labels[] = {"Tune", "Check bands", "Calibrate"};
  sim_clear();
  draw_menu("Matchet", labels, 3, 1);
  const sim_text_t *on = find_text("Check bands"), *off = find_text("Tune");
  CHECK(on && sim_pixel(10, on->y) == COLOR_SELECTED, "the focused button is neon green");
  CHECK(on && pixels_in(on, COLOR_BLACK) > 0 && pixels_in(on, COLOR_WHITE) == 0, "its label is black");
  CHECK(off && sim_pixel(10, off->y) == COLOR_BUTTON, "the others are dark green");
  CHECK(off && pixels_in(off, COLOR_WHITE) > 0, "with white labels");

  preset_list_t list = {.selected = 3};
  sim_clear();
  draw_preset_list(&list);
  const sim_text_t *row = find_text("40m");
  CHECK(row && pixels_in(row, COLOR_BLACK) > 0 && pixels_in(row, COLOR_WHITE) == 0, "a selected list row: black text");
  row = find_text("Back");  // drawn blue when not selected
  CHECK(row && pixels_in(row, COLOR_BAND) > 0, "Back keeps its color off the selection");
}

// User 2026-12-17: Matchet's version at the top of Home. The widest the build allows (screens.h: X.Y.Z with
// up to two digits each, and bN for a beta) ends left of the battery, and a battery change doesn't erase it.
static void the_widest_version_stays_whole_beside_the_battery(void) {
  static const char *const labels[] = {"Bands"};
  const char *title = "Matchet 88.88.88b8";  // 8 is as wide as any digit
  CHECK(sizeof "88.88.88b8" - 1 == MATCHET_VERSION_MAX, "the widest form is the longest allowed");
  CHECK(4 + gfx_text_width(title, &font_body) <= BATTERY_LEFT - 4, "\"%s\" is %d wide", title, gfx_text_width(title, &font_body));
  static color_t whole[TITLE_ROWS][SCREEN_W];
  sim_clear();
  draw_menu(title, labels, 1, 0); draw_battery(3600);
  screens_keep(true);
  draw_menu(title, labels, 1, 0); draw_battery(4150);  // 100%: the widest battery
  screens_keep(false);
  for (int y = 0; y < TITLE_ROWS; y++) for (int x = 0; x < SCREEN_W; x++) whole[y][x] = sim_pixel(x, y);
  sim_clear();
  draw_menu(title, labels, 1, 0); draw_battery(4150);
  int bad = 0;
  for (int y = 0; y < TITLE_ROWS; y++) for (int x = 0; x < SCREEN_W; x++) bad += whole[y][x] != sim_pixel(x, y);
  CHECK(!bad, "a battery change redrew the title line differently: %d pixels", bad);
}

static void the_preset_list_shows_the_selection_and_scrolls_to_it(void) {
  char why[160];
  preset_list_t list = {.selected = 3};  // presets.py order: 160m, 80m, 60m, 40m
  sim_clear();
  draw_preset_list(&list);
  const sim_text_t *t = find_text("40m");
  CHECK(t != NULL, "40m is on screen");
  CHECK(t && sim_pixel(2, t->y + 1) == COLOR_SELECTED, "its row is highlighted");
  CHECK(sim_check(why, sizeof why), "preset list: %s", why);

  list.selected = PRESET_COUNT - 1;  // FM broadcast, last: the list scrolls to keep it on screen
  sim_clear();
  draw_preset_list(&list);
  t = find_text("FM broadcast");
  CHECK(t && t->y + t->h <= SCREEN_H, "FM broadcast scrolled into view");
  CHECK(find_text("160m") == NULL, "the top of the list scrolled off");
  CHECK(sim_check(why, sizeof why), "scrolled list: %s", why);
}

// UI review 2026-12-15: a list longer than the screen shows which way there's more. Since 2026-12-19 (user:
// everything by touch) as rows to tap, "More above" at the top and "More below" at the bottom, each with an
// arrow, in place of the title line's arrows.
static void the_preset_list_shows_which_way_there_is_more(void) {
  preset_list_t list = {.back = true};
  sim_clear();
  draw_preset_list(&list);
  const sim_text_t *below = find_text("More below");
  CHECK(below && !find_text("More above"), "at the top: more below only");
  CHECK(below && below->y + below->h > SCREEN_H - 26, "the bottom row");
  list = (preset_list_t){.selected = 12};  // the 14th row: scrolled, more below
  sim_clear();
  draw_preset_list(&list);
  const sim_text_t *above = find_text("More above");
  CHECK(above && find_text("More below"), "in the middle: both");
  CHECK(above && above->y < 28 + 24, "the first row under the title");
  const sim_text_t *lit = find_text(presets[12].name);
  CHECK(lit && sim_pixel(2, lit->y + 1) == COLOR_SELECTED, "the highlighted preset still shows, not under a More row");
  list.selected = PRESET_COUNT - 1;
  sim_clear();
  draw_preset_list(&list);
  CHECK(!find_text("More below") && find_text("More above"), "at the bottom: more above only");
  CHECK(find_text(presets[PRESET_COUNT - 1].name) != NULL, "the last preset shows");
  char why[160];
  CHECK(sim_check(why, sizeof why), "the More rows fit: %s", why);
}

static void a_message_fits_however_long_it_is(void) {
  char why[160];
  // From the msg USB command: header and text are whatever the computer sends.
  sim_clear();
  draw_message("Saved", "Calibration 40m");
  CHECK(sim_check(why, sizeof why), "a short message fits: %s", why);
  CHECK(find_text("Saved") && find_text("Calibration 40m"), "both lines shown");
  char longer[400];
  memset(longer, 'W', sizeof longer - 1);  // W: the widest letter
  longer[sizeof longer - 1] = 0;
  sim_clear();
  draw_message(longer, longer);
  CHECK(sim_check(why, sizeof why), "a 399-letter message is cut to fit: %s", why);
  sim_clear();
  draw_message(NULL, "only text");
  CHECK(sim_check(why, sizeof why) && find_text("only text"), "no header: %s", why);
  sim_clear();
  draw_message("only header", NULL);
  CHECK(sim_check(why, sizeof why) && find_text("only header"), "no text: %s", why);
}

static void the_dfu_screen_says_how_to_leave(void) {
  char why[160];
  sim_clear();
  draw_dfu();
  CHECK(sim_check(why, sizeof why), "fits: %s", why);
  CHECK(find_text("Firmware update mode") != NULL, "says what mode it's in");
  CHECK(find_text("Power off and on to leave") != NULL, "says how to get out");
}

static void megahertz_are_written_without_trailing_zeros(void) {
  struct { uint32_t hz; const char *want; } cases[] = {
    {7014500, "7.0145"},           // a zero right after the point stays
    {6785500, "6.7855"}, {108000000, "108"}, {121940000, "121.94"},
    {0, "0"}, {1, "0.000001"}, {999999, "0.999999"},
    {4294967295u, "4294.967295"},  // the largest the NanoVNA's frequencies can hold
  };
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    char got[16];
    format_mhz(got, sizeof got, cases[i].hz);
    CHECK(strcmp(got, cases[i].want) == 0, "%u Hz: \"%s\", want \"%s\"", (unsigned)cases[i].hz, got, cases[i].want);
  }
  char tiny[4];
  format_mhz(tiny, sizeof tiny, 121940000);
  CHECK(strlen(tiny) == 3, "cut to fit a small buffer, still ended: \"%s\"", tiny);
}

int main(void) {
  the_checker_catches_overlap_and_text_off_the_screen();
  text_is_drawn_in_its_color();
  glyphs_keep_their_widths();
  the_selection_is_neon_green_with_black_text();
  the_widest_version_stays_whole_beside_the_battery();
  the_preset_list_shows_the_selection_and_scrolls_to_it();
  the_preset_list_shows_which_way_there_is_more();
  a_message_fits_however_long_it_is();
  megahertz_are_written_without_trailing_zeros();
  the_dfu_screen_says_how_to_leave();
  printf("%s\n", failures ? "FAILED" : "ok: simulator tests");
  return failures ? 1 : 0;
}
