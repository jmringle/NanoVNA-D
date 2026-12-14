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

int main(void) {
  the_checker_catches_overlap_and_text_off_the_screen();
  text_is_drawn_in_its_color();
  glyphs_keep_their_widths();
  the_preset_list_shows_the_selection_and_scrolls_to_it();
  printf("%s\n", failures ? "FAILED" : "ok: simulator tests");
  return failures ? 1 : 0;
}
