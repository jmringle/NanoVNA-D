/*
 * Matchet's controls (Radio repo, matchet/docs/plans/handheld-ui.md, foundation criterion 3): jog left,
 * right and press, and touch, do the same things, and every screen works with the jog alone. Events go
 * through controls_event; controls_draw draws the result in the simulator. Touch is in portrait screen coordinates.
 *   make -C matchet controls-test
 */
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/ui.h"
#include "../ui/screens.h"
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

static ui_event_t jog(ui_event_kind_t kind) { return (ui_event_t){.kind = kind}; }
// The preset list, through Home's Bands (no NanoVNA functions: Bands is all Home has).
static ui_state_t fresh(void) {
  ui_state_t ui;
  controls_init(&ui, NULL);
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}
static ui_event_t touch(int x, int y) { return (ui_event_t){.kind = UI_TOUCH, .x = x, .y = y}; }

static void the_jog_moves_the_selection_and_stops_at_the_ends(void) {
  ui_state_t ui = fresh();
  CHECK(ui.screen == SCREEN_PRESETS && ui.selected == 0 && !ui.list_back, "Bands: the preset list, first preset");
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
  CHECK(on_screen(&ui, "6.786-7.515 MHz"), "its sweep, to the kHz (worked by hand: 7.0-7.3 MHz plus 214.5 kHz)");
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

static void sweep_nothing(uint32_t start, uint32_t stop) { (void)start; (void)stop; }
static const nanovna_ops_t sweeps = {.tune = sweep_nothing};

static bool lit(const ui_state_t *ui, const char *label) {  // drawn on the highlight
  sim_clear();
  controls_draw(ui);
  const sim_text_t *t = drawn(label);
  return t && sim_pixel(t->x - 2 > 0 ? t->x - 2 : 0, t->y + 1) == COLOR_SELECTED;
}

// Home (Home criteria 1-2): one column of big buttons; without sweeps only Bands.
static void home_is_a_column_of_buttons(void) {
  ui_state_t ui;
  controls_init(&ui, &sweeps);
  CHECK(ui.screen == SCREEN_HOME && on_screen(&ui, "Matchet " MATCHET_VERSION), "power on: Home, with the version");
  CHECK(strcmp(MATCHET_VERSION, "dev") == 0, "a build that isn't a release says dev");
  const sim_text_t *b = (sim_clear(), controls_draw(&ui), drawn("Bands"));
  const sim_text_t *c = drawn("Check all bands"), *t = drawn("Test balun");
  CHECK(b && c && t && b->y < c->y && c->y < t->y, "Bands, Check all bands, Test transformer, top to bottom");
  CHECK(!on_screen(&ui, "160m"), "no presets on Home");
  CHECK(lit(&ui, "Bands") && !lit(&ui, "Check all bands"), "Bands highlighted first");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(lit(&ui, "Check all bands"), "right: down to Check all bands");
  for (int i = 0; i < 5; i++) controls_event(&ui, jog(UI_RIGHT));  // past the end: stays
  CHECK(lit(&ui, "Chart"), "the last (Chart) stays lit");
  CHECK(!on_screen(&ui, "SWR chart") && !on_screen(&ui, "Smith chart"), "one Chart button, its switch for Smith");
  for (int i = 0; i < 7; i++) controls_event(&ui, jog(UI_LEFT));
  CHECK(lit(&ui, "Bands"), "left past the top: Bands");
  controls_init(&ui, &sweeps);
  t = (sim_clear(), controls_draw(&ui), drawn("Test balun"));
  if (t) controls_event(&ui, touch(t->x + 2, t->y + 2));
  CHECK(ui.screen == SCREEN_TRANSFORMER_SETUP, "a tap opens Test transformer");
  controls_init(&ui, NULL);
  CHECK(on_screen(&ui, "Bands") && !on_screen(&ui, "Check all bands") && !on_screen(&ui, "Test balun") &&
        !on_screen(&ui, "Cable check") && !on_screen(&ui, "Chart"),
        "no sweeps: only Bands");
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_PRESETS, "and it opens");
}

// The list's Back row (Home criterion 3): up from 160m, and back to Home on Bands; the preset is kept.
static void the_list_goes_back_home(void) {
  ui_state_t ui = fresh();
  CHECK(on_screen(&ui, "Back") && !on_screen(&ui, "Check HF bands"), "a Back row, no tool rows");
  controls_event(&ui, jog(UI_LEFT));
  CHECK(ui.list_back && lit(&ui, "Back"), "left from 160m: Back");
  controls_event(&ui, jog(UI_LEFT));
  CHECK(ui.list_back, "left past Back: stays");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(!ui.list_back && ui.selected == 0, "right: 160m again");
  for (int i = 0; i < 3; i++) controls_event(&ui, jog(UI_RIGHT));  // 40m
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));   // up to Back
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_HOME && lit(&ui, "Bands"), "Back: Home, on Bands");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_PRESETS && ui.selected == 0 && !ui.list_back, "Bands again: on the preset");
  ui = fresh();
  const sim_text_t *back = (sim_clear(), controls_draw(&ui), drawn("Back"));
  if (back) controls_event(&ui, touch(back->x + 2, back->y + 2));
  CHECK(ui.screen == SCREEN_HOME, "a tap on Back too");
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

// Touch alone reaches every preset (user 2026-12-19: everything by touch as well as the jog). A tap on a row
// opens it, so the list can't scroll by tapping rows: "More below" and "More above" page it.
static void every_preset_can_be_reached_by_touch_alone(void) {
  for (unsigned want = 0; want < PRESET_COUNT; want++) {
    ui_state_t ui = fresh();
    const sim_text_t *row = NULL;
    for (int pages = 0; pages < 10 && !row; pages++) {
      sim_clear();
      controls_draw(&ui);
      row = drawn(presets[want].name);
      if (row) break;
      const sim_text_t *more = drawn("More below");
      if (!more) break;
      controls_event(&ui, touch(more->x + 2, more->y + 2));
      CHECK(ui.screen == SCREEN_PRESETS, "More below pages the list, it opens nothing");
    }
    CHECK(row != NULL, "%s reached by touch", presets[want].name);
    if (!row) continue;
    controls_event(&ui, touch(row->x + 2, row->y + 2));
    CHECK(ui.screen == SCREEN_PRESET_DETAIL && ui.selected == want, "a tap opens %s", presets[want].name);
  }
  ui_state_t ui = fresh();  // and back up
  for (int pages = 0; pages < 10; pages++) {
    sim_clear();
    controls_draw(&ui);
    const sim_text_t *more = drawn("More below");
    if (!more) break;
    controls_event(&ui, touch(more->x + 2, more->y + 2));
  }
  for (int pages = 0; pages < 10; pages++) {
    sim_clear();
    controls_draw(&ui);
    const sim_text_t *more = drawn("More above");
    if (!more) break;
    controls_event(&ui, touch(more->x + 2, more->y + 2));
  }
  sim_clear();
  controls_draw(&ui);
  CHECK(drawn("Back") && drawn(presets[0].name), "More above pages back to the top");
  const unsigned before = ui.selected;
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.selected == before + 1, "after paging, the jog carries on from the highlighted row");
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

// Battery and power-on (Battery and power-on criteria 1-3).
static color_t text_color(const sim_text_t *t) {  // the first lit pixel of drawn text
  for (int y = t->y; y < t->y + t->h; y++)
    for (int x = t->x; x < t->x + t->w; x++)
      if (sim_pixel(x, y) != COLOR_BLACK) return sim_pixel(x, y);
  return COLOR_BLACK;
}
static bool any_volts(const ui_state_t *ui) {  // any battery text drawn: volts ending " V", or "N%"
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++) {
    const char *t = sim_texts()[i].text;
    const size_t n = strlen(t);
    if ((n >= 2 && strcmp(t + n - 2, " V") == 0) || (n >= 2 && t[n - 1] == '%' && t[0] >= '0' && t[0] <= '9')) return true;
  }
  return false;
}
static void battery_on_home(void) {
  ui_state_t ui;
  controls_init(&ui, &sweeps);
  CHECK(!any_volts(&ui) && battery_tenths(ui.battery_mv) < 0, "not read yet: no battery shown");
  // User 2026-12-16: a percent, not volts. Voltage can't place a lithium cell's middle charge accurately
  // (Battery University BU-903), so a rough one: NanoVNA-D's icon scale (3.2-4.1 V), to the nearest 25%.
  // No "~" in front (user 2026-12-16: close is fine).
  ui.battery_mv = 3920;
  const sim_text_t *t = (sim_clear(), controls_draw(&ui), drawn("75%"));
  CHECK(t && t->x + t->w <= SCREEN_W - 4 && t->y < 28, "3.92 V (80%% of the scale): '75%%' at the right of the title line");
  CHECK(t && text_color(t) == COLOR_WHITE, "in white");
  CHECK(battery_percent(4300) == 100 && battery_percent(3988) == 100 && battery_percent(3987) == 75 &&
        battery_percent(3700) == 50 && battery_percent(3538) == 50 && battery_percent(3537) == 25 &&
        battery_percent(3313) == 25 && battery_percent(3312) == 0 && battery_percent(3000) == 0,
        "the nearest 25%%: 3.9875 V and up 100, 3.7 V 50, under 3.3125 V 0; above and below the scale clamped");
  CHECK(battery_percent(-1) < 0 && battery_percent(0) < 0, "none for no reading");
  ui.battery_mv = 3290;
  t = (sim_clear(), controls_draw(&ui), drawn("0%"));
  CHECK(t && text_color(t) == COLOR_POOR, "under 3.3 V (3.29): the warning color");
  ui.battery_mv = -1;
  CHECK(!any_volts(&ui), "a unit that can't measure it: nothing, no guess");
  CHECK(battery_looks_same(3921, 3938), "noise inside a step: no redraw");
  CHECK(!battery_looks_same(3290, 3310), "crossing the warning, though both show 0%%: a redraw");
  CHECK(!battery_looks_same(3537, 3538), "a new step: a redraw");
  CHECK(!battery_looks_same(-1, 3900), "a first reading: a redraw");
  ui.battery_mv = 4300;
  controls_event(&ui, jog(UI_PRESS));  // Bands
  CHECK(!any_volts(&ui), "only Home shows it");
  char why[160];
  ui_state_t home;
  controls_init(&home, &sweeps);
  for (int mv = 3000; mv <= 4400; mv += 100) {
    home.battery_mv = (int16_t)mv;
    sim_clear();
    controls_draw(&home);
    CHECK(sim_check(why, sizeof why), "%d mV: fits (%s)", mv, why);
  }
}
// Settings (Settings criteria 1-5): last on Home; touch calibration; the firmware update mode asks first.
static int touch_cals, dfus;
static void count_touch_cal(void) { touch_cals++; }
static void count_dfu(void) { dfus++; }
static const nanovna_ops_t with_settings = {.tune = sweep_nothing, .touch_cal = count_touch_cal, .dfu = count_dfu};

static void settings(void) {
  char why[160];
  ui_state_t ui;
  controls_init(&ui, &with_settings);
  touch_cals = dfus = 0;
  const sim_text_t *s = (sim_clear(), controls_draw(&ui), drawn("Settings")), *m = drawn("Chart");
  CHECK(s && m && m->y < s->y, "Settings is last on Home, below Chart");
  CHECK(sim_check(why, sizeof why), "Home's six buttons fit (%s)", why);
  for (int i = 0; i < 9; i++) controls_event(&ui, jog(UI_RIGHT));
  CHECK(lit(&ui, "Settings"), "the jog reaches Settings");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_SETTINGS && lit(&ui, "Touch calibration") && on_screen(&ui, "Firmware update") &&
        on_screen(&ui, "Back"), "Settings: Touch calibration lit, Firmware update, Back");
  CHECK(sim_check(why, sizeof why), "Settings fits (%s)", why);
  controls_event(&ui, jog(UI_PRESS));
  CHECK(touch_cals == 1 && ui.screen == SCREEN_SETTINGS, "Touch calibration runs, back on Settings");
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_DFU_ASK && lit(&ui, "Back") && on_screen(&ui, "Enter") && dfus == 0,
        "Firmware update asks first, Back lit");
  CHECK(sim_check(why, sizeof why), "the question fits (%s)", why);
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(lit(&ui, "Enter") && dfus == 0, "moving to Enter doesn't enter");
  controls_event(&ui, touch(2, 2));
  CHECK(dfus == 0 && ui.screen == SCREEN_DFU_ASK, "a tap on nothing doesn't either");
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_SETTINGS && dfus == 0, "Back: Settings, no update mode");
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(dfus == 1, "Enter: the update mode");
  controls_init(&ui, &with_settings);
  for (int i = 0; i < 9; i++) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_HOME && lit(&ui, "Settings"), "Settings' Back: Home, on Settings");
  s = (sim_clear(), controls_draw(&ui), drawn("Settings"));
  if (s) controls_event(&ui, touch(s->x + 2, s->y + 2));
  CHECK(ui.screen == SCREEN_SETTINGS, "a tap opens Settings");
  const nanovna_ops_t only_dfu = {.dfu = count_dfu};
  controls_init(&ui, &only_dfu);
  CHECK(on_screen(&ui, "Bands") && on_screen(&ui, "Settings") && !on_screen(&ui, "Chart"),
        "no sweeps: Bands and Settings");
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_SETTINGS && !on_screen(&ui, "Touch calibration") && lit(&ui, "Firmware update"),
        "no touch calibration given: its button hidden");
  const nanovna_ops_t only_touch = {.touch_cal = count_touch_cal};
  controls_init(&ui, &only_touch);
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(on_screen(&ui, "Touch calibration") && !on_screen(&ui, "Firmware update"), "no DFU given: its button hidden");
  for (int i = 0; i < 3; i++) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_HOME, "and the last button is Back");
  controls_init(&ui, &sweeps);
  CHECK(!on_screen(&ui, "Settings"), "neither function: no Settings");
}

// Settings criterion 7: the message when a touch calibration isn't kept fits, whole.
static void touch_calibration_not_kept(void) {
  char why[160];
  sim_clear();
  draw_message("Touch calibration not kept", "Touch each cross: try again");
  CHECK(sim_check(why, sizeof why), "fits (%s)", why);
  CHECK(drawn("Touch calibration not kept") && drawn("Touch each cross: try again"), "both lines whole, not cut off");
}

static void power_on_screen(void) {
  char why[160];
  sim_clear();
  draw_splash();
  CHECK(sim_check(why, sizeof why), "the power-on screen fits (%s)", why);
  CHECK(drawn("Matchet") != NULL, "it names Matchet");
  // The M icon (icon.svg, 2026-12-19): a cyan dot at the bottom of the M's V, green legs, and the body
  // showing between the M's two peaks (the middle dips; it isn't a bar across the top).
  CHECK(sim_pixel(SPLASH_DOT_X, SPLASH_DOT_Y) == COLOR_ICON_DOT, "the cyan match dot");
  CHECK(sim_pixel(65, 143) == COLOR_ICON_TRACE, "the M's left leg (icon.svg 230, 530)");
  CHECK(sim_pixel(174, 143) == COLOR_ICON_TRACE, "the M's right leg (icon.svg 794, 530)");
  CHECK(sim_pixel(SCREEN_W / 2, 98) == COLOR_ICON_BODY, "between the M's peaks (icon.svg 512, 300)");
  CHECK(sim_pixel(SCREEN_W / 2, SPLASH_ICON_Y + 4) == COLOR_ICON_BODY, "the icon's body");
}

int main(void) {
  the_jog_moves_the_selection_and_stops_at_the_ends();
  press_opens_the_preset_and_press_again_comes_back();
  a_preset_touching_a_restricted_band_shows_the_notice();
  touch_does_what_the_jog_does();
  every_preset_can_be_reached_by_touch_alone();
  home_is_a_column_of_buttons();
  the_list_goes_back_home();
  every_preset_can_be_reached_with_the_jog_alone();
  battery_on_home();
  power_on_screen();
  settings();
  touch_calibration_not_kept();
  printf("%s\n", failures ? "FAILED" : "ok: controls tests");
  return failures ? 1 : 0;
}
