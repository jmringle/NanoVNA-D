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

// Lit pixels in the title line's right end, left or right half: where the list's arrows go.
static unsigned arrow_pixels(bool down) {
  unsigned lit = 0;
  for (int x = SCREEN_W - 40 + (down ? 20 : 0); x < SCREEN_W - 20 + (down ? 20 : 0); x++)
    for (int y = 0; y < 28; y++) lit += sim_pixel(x, y) != COLOR_BLACK;
  return lit;
}

// UI review 2026-12-15: a list longer than the screen shows which way there's more.
static void the_preset_list_shows_which_way_there_is_more(void) {
  preset_list_t list = {.back = true};
  sim_clear();
  draw_preset_list(&list);
  CHECK(arrow_pixels(true) > 0 && arrow_pixels(false) == 0, "at the top: more below only");
  list = (preset_list_t){.selected = 12};  // the 14th row: two scrolled off the top, more below
  sim_clear();
  draw_preset_list(&list);
  CHECK(arrow_pixels(true) > 0 && arrow_pixels(false) > 0, "in the middle: both");
  list.selected = PRESET_COUNT - 1;
  sim_clear();
  draw_preset_list(&list);
  CHECK(arrow_pixels(true) == 0 && arrow_pixels(false) > 0, "at the bottom: more above only");
  char why[160];
  CHECK(sim_check(why, sizeof why), "the arrows fit: %s", why);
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
  the_preset_list_shows_the_selection_and_scrolls_to_it();
  the_preset_list_shows_which_way_there_is_more();
  a_message_fits_however_long_it_is();
  megahertz_are_written_without_trailing_zeros();
  the_dfu_screen_says_how_to_leave();
  printf("%s\n", failures ? "FAILED" : "ok: simulator tests");
  return failures ? 1 : 0;
}
