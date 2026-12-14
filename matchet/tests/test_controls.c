/*
 * Matchet's controls (Radio repo, matchet/docs/plans/handheld-ui.md, foundation criterion 3): jog left,
 * right and press, and touch, do the same things, and every screen works with the jog alone. Events go
 * through controls_event; controls_draw draws the result in the simulator. Touch is in portrait screen coordinates.
 *   make -C matchet controls-test
 */
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/check.h"
#include "../ui/ui.h"
#include "../tables.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static bool on_screen(ui_state_t *ui, const char *text) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0) return true;
  return false;
}

static const sim_text_t *drawn(const char *text) {
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0) return &sim_texts()[i];
  return NULL;
}

static ui_state_t fresh(void) { ui_state_t ui; controls_init(&ui, NULL); return ui; }
static ui_event_t jog(ui_event_kind_t kind) { return (ui_event_t){.kind = kind}; }
static ui_event_t touch(int x, int y) { return (ui_event_t){.kind = UI_TOUCH, .x = x, .y = y}; }

static void the_jog_moves_the_selection_and_stops_at_the_ends(void) {
  ui_state_t ui = fresh();
  CHECK(ui.screen == SCREEN_PRESETS && ui.selected == 0, "starts on the preset list, first preset");
  controls_event(&ui, jog(UI_LEFT));
  CHECK(ui.list_check == CHECK_VHF, "left from the first preset: the check rows above it (test_check.c)");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.list_check == 0 && ui.selected == 0, "and right: the first preset again");
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.selected == 2, "right twice: the third preset, got %u", ui.selected);
  for (unsigned i = 0; i < PRESET_COUNT + 3; i++) controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.selected == PRESET_COUNT - 1, "right past the end stays on the last");
}

static void press_opens_the_preset_and_press_again_comes_back(void) {
  ui_state_t ui = fresh();
  for (int i = 0; i < 3; i++) controls_event(&ui, jog(UI_RIGHT));  // 40m: presets.py order 160m, 80m, 60m, 40m
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_PRESET_DETAIL, "press opens the preset");
  CHECK(on_screen(&ui, "40m"), "its name");
  CHECK(on_screen(&ui, "6.7855-7.5145 MHz"), "its sweep (worked by hand: 7.0-7.3 MHz plus 214.5 kHz)");
  CHECK(!on_screen(&ui, "Restricted band"), "40 m touches no restricted band: no notice");
  controls_event(&ui, jog(UI_PRESS));  // Back has the focus: the jog alone gets out
  CHECK(ui.screen == SCREEN_PRESETS && ui.selected == 3, "back on the list, still on 40m");
}

static void a_preset_touching_a_restricted_band_shows_the_notice(void) {
  ui_state_t ui = fresh();
  while (strcmp(presets[ui.selected].name, "Airband") != 0) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(on_screen(&ui, "Restricted band"), "the notice");
  CHECK(on_screen(&ui, "108-121.94 MHz"), "the band, as the app's notice names it");
  CHECK(on_screen(&ui, "47 CFR 15.205(a): keep it brief"), "and the rule");
}

static void touch_does_what_the_jog_does(void) {
  ui_state_t ui = fresh();
  sim_clear();
  controls_draw(&ui);
  const sim_text_t *row = drawn("20m");
  CHECK(row != NULL, "20m is on the first page");
  if (!row) return;
  controls_event(&ui, touch(row->x + 2, row->y + 2));  // a tap on the row: select it and open it
  CHECK(ui.screen == SCREEN_PRESET_DETAIL && strcmp(presets[ui.selected].name, "20m") == 0, "the tap opened 20m");
  sim_clear();
  controls_draw(&ui);
  const sim_text_t *back = drawn("Back");
  CHECK(back != NULL, "a Back button");
  if (!back) return;
  controls_event(&ui, touch(SCREEN_W - 1, SCREEN_H / 2));  // nowhere in particular
  CHECK(ui.screen == SCREEN_PRESET_DETAIL, "a tap on nothing does nothing");
  controls_event(&ui, touch(back->x + 2, back->y + 2));
  CHECK(ui.screen == SCREEN_PRESETS && strcmp(presets[ui.selected].name, "20m") == 0, "Back by touch");
  controls_event(&ui, touch(-5, 400));  // off the screen (a touch panel can report it)
  CHECK(ui.screen == SCREEN_PRESETS, "a tap off the screen does nothing");
}

static void every_preset_can_be_reached_with_the_jog_alone(void) {
  ui_state_t ui = fresh();
  char why[160];
  for (unsigned i = 0; i < PRESET_COUNT; i++) {
    controls_event(&ui, jog(UI_PRESS));
    CHECK(ui.screen == SCREEN_PRESET_DETAIL && on_screen(&ui, presets[i].name), "%s opens", presets[i].name);
    CHECK(sim_check(why, sizeof why), "%s detail: %s", presets[i].name, why);
    controls_event(&ui, jog(UI_PRESS));
    controls_event(&ui, jog(UI_RIGHT));
  }
}

int main(void) {
  the_jog_moves_the_selection_and_stops_at_the_ends();
  press_opens_the_preset_and_press_again_comes_back();
  a_preset_touching_a_restricted_band_shows_the_notice();
  touch_does_what_the_jog_does();
  every_preset_can_be_reached_with_the_jog_alone();
  printf("%s\n", failures ? "FAILED" : "ok: controls tests");
  return failures ? 1 : 0;
}
