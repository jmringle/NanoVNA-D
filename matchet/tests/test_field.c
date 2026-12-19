/*
 * The Field view (user 2026-12-19, Radio repo matchet/docs/plans/field-view-and-touch.md): from a band's Chart,
 * the whole screen green, yellow or red for the SWR at the cursor, the SWR big in the middle and GOOD, CLOSE
 * or HIGH under it, swept live, for tuning outdoors:
 *   make -C matchet field-test
 * 40m sweeps 6785500-7514500 Hz in 101 points; the cursor starts at the graph's middle, point 50 (7.15 MHz).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/tune.h"
#include "../ui/ui.h"
#include "../tables.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static char swept[48];
static void fake_sweep(uint32_t start, uint32_t stop) { snprintf(swept, sizeof swept, "%u-%u", (unsigned)start, (unsigned)stop); }
static const nanovna_ops_t ops = {.tune = fake_sweep};

static ui_event_t jog(ui_event_kind_t kind) { return (ui_event_t){.kind = kind}; }
static ui_event_t tap_at(int x, int y) { return (ui_event_t){.kind = UI_TOUCH, .x = x, .y = y}; }
static ui_event_t tap(const sim_text_t *t) { return tap_at(t->x + 2, t->y + 2); }

static const sim_text_t *shown(const ui_state_t *ui, const char *text) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0) return &sim_texts()[i];
  return NULL;
}

static unsigned preset_index(const char *name) {
  for (unsigned i = 0; i < PRESET_COUNT; i++)
    if (strcmp(presets[i].name, name) == 0) return i;
  failures++;
  printf("FAIL: no preset %s\n", name);
  return 0;
}

// The preset's detail screen, then jog to Chart (Back, Chart) and press.
static ui_state_t charting(const char *preset) {
  ui_state_t ui;
  swept[0] = 0;
  controls_init(&ui, &ops);
  controls_event(&ui, jog(UI_PRESS));  // Home: Bands
  ui.selected = preset_index(preset);
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

// Every point SWR `swr` (gamma on the real axis); a dip of 1.0 at point `dip` if it's under 101.
static void sweep_swr(ui_state_t *ui, float swr, unsigned dip) {
  static float g[101][2];
  for (unsigned i = 0; i < 101; i++) {
    const float s = i == dip ? 1.0f : swr;
    g[i][0] = isinf(s) ? 1.0f : (s - 1.0f) / (s + 1.0f);
    g[i][1] = s == s ? 0.0f : NAN;
  }
  controls_sweep(ui, (const float (*)[2])g, 101);
}

static ui_state_t in_field(const char *preset) {
  ui_state_t ui = charting(preset);
  const sim_text_t *field = shown(&ui, "Field");
  if (field) controls_event(&ui, tap(field));
  return ui;
}

static void a_band_chart_has_a_field_button(void) {
  ui_state_t ui = charting("40m");
  sweep_swr(&ui, 1.2f, 101);
  const sim_text_t *field = shown(&ui, "Field");
  CHECK(field != NULL, "a Field button on the band's Chart");
  CHECK(field && field->y > SCREEN_H - 40, "in the bottom row, with Back, Smith and the antenna type");
  CHECK(shown(&ui, "Back") && shown(&ui, "Smith") && shown(&ui, "Dipole"), "the other three still there");
  char why[160];
  shown(&ui, "Field");
  CHECK(sim_check(why, sizeof why), "the four fit (%s)", why);
  field = shown(&ui, "Field");
  if (field) controls_event(&ui, tap(field));
  CHECK(ui.screen == SCREEN_FIELD, "a tap opens the Field view");

  ui = charting("40m");  // the jog: a press leaves the cursor for Back, then past the switch and the type
  controls_event(&ui, jog(UI_PRESS));
  for (int i = 0; i < 3; i++) controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.focus == CHART_FOCUS_FIELD, "the jog reaches Field after the type");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.focus == CHART_FOCUS_FIELD, "and stops there");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_FIELD, "a press opens it");
}

static void it_keeps_sweeping_the_band(void) {
  ui_state_t ui = in_field("40m");
  uint32_t start, stop;
  CHECK(controls_sweep_range(&ui, &start, &stop) && start == 6785500 && stop == 7514500, "the band's own sweep");
  sweep_swr(&ui, 2.0f, 101);
  CHECK(ui.tune.count == 101, "each sweep comes in");
  CHECK(shown(&ui, "2.00") != NULL, "and shows");
  sweep_swr(&ui, 1.3f, 101);
  CHECK(shown(&ui, "1.30") != NULL, "live: the next one replaces it");
}

static unsigned black_in(const sim_text_t *t) {  // the text's own pixels: black ink
  unsigned n = 0;
  for (int y = t->y; y < t->y + t->h; y++) for (int x = t->x; x < t->x + t->w; x++) n += sim_pixel(x, y) == COLOR_BLACK;
  return n;
}

static unsigned corner_is(color_t c) {  // the four corners, and a spot either side of the middle
  return (sim_pixel(1, 1) == c) + (sim_pixel(SCREEN_W - 2, 1) == c) + (sim_pixel(1, SCREEN_H - 2) == c) +
         (sim_pixel(SCREEN_W - 2, SCREEN_H - 2) == c) + (sim_pixel(4, SCREEN_H / 2) == c) +
         (sim_pixel(SCREEN_W - 5, SCREEN_H / 2) == c);
}

static void the_whole_screen_is_the_zones_color(void) {
  static const struct { float swr; const char *value, *word; color_t color; } cases[] = {
    {1.2f, "1.20", "GOOD", COLOR_GOOD},  {1.49f, "1.49", "GOOD", COLOR_GOOD},
    {1.5f, "1.50", "CLOSE", COLOR_OK},   {2.5f, "2.50", "CLOSE", COLOR_OK},
    {3.99f, "3.99", "CLOSE", COLOR_OK},  {4.0f, "4.00", "HIGH", COLOR_POOR},
    {6.0f, "6.00", "HIGH", COLOR_POOR},  {INFINITY, ">10", "HIGH", COLOR_POOR},  // nothing attached
  };
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    ui_state_t ui = in_field("40m");
    sweep_swr(&ui, cases[i].swr, 101);
    const sim_text_t *value = shown(&ui, cases[i].value);
    CHECK(value != NULL, "%s: the SWR shown", cases[i].value);
    CHECK(value && value->h >= 40, "%s: big (the 56-px digits)", cases[i].value);
    CHECK(value && value->x + value->w / 2 >= SCREEN_W / 2 - 3 && value->x + value->w / 2 <= SCREEN_W / 2 + 3,
          "%s: centered across", cases[i].value);
    CHECK(value && value->y > SCREEN_H / 4 && value->y + value->h < SCREEN_H * 3 / 4, "%s: in the middle", cases[i].value);
    const sim_text_t *word = shown(&ui, cases[i].word);
    CHECK(word && value && word->y >= value->y + value->h, "%s: %s under it", cases[i].value, cases[i].word);
    CHECK(corner_is(cases[i].color) == 6, "%s: the whole screen its color", cases[i].value);
    CHECK(value && black_in(value) > 50, "%s: black digits (readable in sun)", cases[i].value);
    char why[160];
    shown(&ui, cases[i].value);
    CHECK(sim_check(why, sizeof why), "%s: fits (%s)", cases[i].value, why);
  }
}

static void it_shows_the_cursor_not_the_best(void) {
  ui_state_t ui = in_field("40m");
  sweep_swr(&ui, 3.0f, 10);  // the dip is at point 10, the cursor at 50
  CHECK(shown(&ui, "3.00") != NULL && shown(&ui, "1.00") == NULL, "the SWR where you'll operate, not the band's best");
  const sim_text_t *top = shown(&ui, "40m 7.15 MHz");
  CHECK(top != NULL && top->y < 40, "the band and the cursor's frequency at the top");
  ui.tune.cursor = 70;  // 7.2958 MHz: to the kHz, as the Chart's cursor line
  CHECK(shown(&ui, "40m 7.296 MHz") != NULL, "rounded to the kHz like the Chart, not 7.2958");
}

static void before_a_sweep_and_with_no_reading(void) {
  ui_state_t ui = in_field("40m");
  CHECK(shown(&ui, "Sweeping...") != NULL, "before the first sweep: Sweeping...");
  CHECK(corner_is(COLOR_BLACK) == 6, "on black, no color yet");
  sweep_swr(&ui, NAN, 101);
  CHECK(shown(&ui, "No reading") != NULL, "a sweep with nothing in it: No reading");
  CHECK(corner_is(COLOR_BLACK) == 6, "on black");
}

static void leaving(void) {
  ui_state_t ui = in_field("40m");
  sweep_swr(&ui, 1.2f, 101);
  ui.tune.cursor = 40;
  controls_event(&ui, tap_at(SCREEN_W / 2, SCREEN_H / 2));
  CHECK(ui.screen == SCREEN_CHART, "a tap anywhere goes back to the Chart");
  CHECK(ui.tune.cursor == 40, "with the cursor where it was");
  CHECK(ui.focus == CHART_FOCUS_FIELD, "Field still focused, so a press opens it again");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_FIELD, "it does");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CHART, "a press goes back too");
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_LEFT));
  CHECK(ui.screen == SCREEN_FIELD, "turning the jog leaves it alone (only a press or tap leaves)");
  const sim_text_t *hint = shown(&ui, "Tap to go back");
  CHECK(hint != NULL && hint->y > SCREEN_H * 3 / 4, "it says how to leave, at the bottom");
}

static void a_restricted_band_keeps_its_notice(void) {
  ui_state_t ui = in_field("Airband");
  sweep_swr(&ui, 1.2f, 101);
  CHECK(shown(&ui, "Restricted band: keep it brief") != NULL, "the restricted-band notice stays");
  char why[160];
  shown(&ui, "Restricted band: keep it brief");
  CHECK(sim_check(why, sizeof why), "and fits (%s)", why);
}

static void an_update_repaints_only_what_changed(void) {
  ui_state_t ui = in_field("40m");
  sweep_swr(&ui, 2.0f, 101);
  field_view_t on_lcd;
  sim_clear();
  draw_field_update(&ui, &on_lcd, false);  // whole
  sim_reset_painted();
  draw_field_update(&ui, &on_lcd, true);
  CHECK(sim_changes() == 0, "the same reading again: nothing painted (no flicker)");
  sweep_swr(&ui, 2.1f, 101);
  sim_reset_painted();
  draw_field_update(&ui, &on_lcd, true);
  CHECK(sim_changes() > 0 && sim_largest_fill() < (unsigned long)SCREEN_W * SCREEN_H / 2,
        "a new number, same color: only the number's area");
  sweep_swr(&ui, 5.0f, 101);
  draw_field_update(&ui, &on_lcd, true);
  CHECK(corner_is(COLOR_POOR) == 6, "a new color: the whole screen");
  // What the update left must be what a whole drawing shows
  CHECK(shown(&ui, "5.00") != NULL, "and the number with it");
}

static void home_charts_have_no_field_button(void) {
  // Field is for a band (user: "the band you're on"); Home's charts over any range keep Back and the switch.
  ui_state_t ui;
  controls_init(&ui, &ops);
  ui.screen = SCREEN_SWEEP;
  ui.focus = CHART_FOCUS_CURSOR;
  CHECK(shown(&ui, "Field") == NULL, "no Field on a chart over any range");
}

int main(void) {
  a_band_chart_has_a_field_button();
  it_keeps_sweeping_the_band();
  the_whole_screen_is_the_zones_color();
  it_shows_the_cursor_not_the_best();
  before_a_sweep_and_with_no_reading();
  leaving();
  a_restricted_band_keeps_its_notice();
  an_update_repaints_only_what_changed();
  home_charts_have_no_field_button();
  printf("%s\n", failures ? "FAILED" : "ok: field tests");
  return failures ? 1 : 0;
}
