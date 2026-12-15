/*
 * The transformer test (Radio repo, matchet/docs/plans/handheld-ui.md, Transformer test criteria 1-8):
 *   make -C matchet transformer-test
 * Expected band points and ideal SWRs are the app's (balun.py), worked out by it on 2026-12-14.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/check.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/transformer.h"
#include "../ui/tune.h"
#include "../ui/ui.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static char swept[48];
static unsigned sweeps_asked, stops;
static void fake_sweep(uint32_t start, uint32_t stop) {
  snprintf(swept, sizeof swept, "%u-%u", (unsigned)start, (unsigned)stop);
  sweeps_asked++;
}
static void fake_stop(void) { stops++; }
static const nanovna_ops_t ops = {.tune = fake_sweep, .stop = fake_stop};

static ui_event_t jog(ui_event_kind_t kind) { return (ui_event_t){.kind = kind}; }

static const sim_text_t *shown(const ui_state_t *ui, const char *text) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0) return &sim_texts()[i];
  return NULL;
}

static unsigned color_in(const sim_text_t *t, color_t c) {
  unsigned n = 0;
  for (int y = t->y; y < t->y + t->h; y++) for (int x = t->x; x < t->x + t->w; x++) n += sim_pixel(x, y) == c;
  return n;
}

// Home, down twice to Test balun, press, and press past What (Transformer) to the ratio.
static ui_state_t setup(void) {
  ui_state_t ui;
  swept[0] = 0;
  sweeps_asked = stops = 0;
  controls_init(&ui, &ops);
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

// Knob style: tilt the ratio `ratio_steps` on, press, tilt the resistor `resistor_steps` on, press (Start
// is lit), press Start.
static ui_state_t started(unsigned ratio_steps, unsigned resistor_steps) {
  ui_state_t ui = setup();
  for (unsigned i = 0; i < ratio_steps; i++) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  for (unsigned i = 0; i < resistor_steps; i++) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

static bool lit(const ui_state_t *ui, const char *label) {
  const sim_text_t *t = shown(ui, label);
  return t && sim_pixel(t->x - 2, t->y + 1) == COLOR_SELECTED;
}

// A sweep of 1.8-54 MHz, 101 points, whose SWR is `swr(i)` at point i (real gamma).
static void sweep(ui_state_t *ui, float (*swr)(unsigned)) {
  static float g[101][2];
  for (unsigned i = 0; i < 101; i++) {
    const float s = swr(i);
    g[i][0] = isnan(s) ? NAN : (s - 1.0f) / (s + 1.0f);
    g[i][1] = isnan(s) ? NAN : 0.0f;
  }
  controls_sweep(ui, (const float (*)[2])g, 101);
}
static float ramp(unsigned i) { return 1.0f + 0.02f * (float)i; }  // the point shows in the SWR
static float nothing(unsigned i) { (void)i; return 39.0f; }
static float unread(unsigned i) { return i == 52 ? NAN : 1.2f; }  // 10 m's point has no reading
static float none(unsigned i) { (void)i; return NAN; }
static float two_at_160m(unsigned i) { return i == 0 ? 2.0f : 3.0f; }  // exactly 2.00: matched (the app: 2 or under)

static void home_opens_the_setup_and_the_jog_turns_its_options(void) {
  ui_state_t ui = setup();
  CHECK(ui.screen == SCREEN_TRANSFORMER_SETUP, "Home's Test balun: the setup");
  CHECK(shown(&ui, "1:1") && shown(&ui, "50 ohm, ideal"), "1:1 with its ideal 50 ohms first");
  CHECK(shown(&ui, "Take the antenna wire off") != NULL, "says to take the antenna off");
  // No restricted-band lines: no antenna is on, the sweep goes into a resistor (user, 2026-12-14).
  CHECK(!shown(&ui, "47 CFR 15.205(a): keep it brief") && !shown(&ui, "restricted bands."), "no restricted-band warning");
  CHECK(lit(&ui, "Ratio") && sweeps_asked == 0, "Ratio lit, nothing sweeping");
  // Tilting turns the ratio (Home criterion 6), both ways and wrapping.
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(lit(&ui, "Ratio") && shown(&ui, "4:1") && shown(&ui, "200 ohm, ideal"), "right: 4:1, the highlight stays");
  controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "1:1") != NULL, "left: back to 1:1 (forward would be 9:1)");
  controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "49:1") && shown(&ui, "2450 ohm, ideal"), "left from 1:1: wraps to 49:1");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(lit(&ui, "Resistor"), "press: on to Resistor");
  static const char *const r49[] = {"2200 ohm", "2400 ohm", "2700 ohm", "2450 ohm, ideal"};
  for (unsigned i = 0; i < 4; i++) {
    controls_event(&ui, jog(UI_RIGHT));
    CHECK(shown(&ui, r49[i]) != NULL, "49:1 resistor %u: %s", i, r49[i]);
  }
  controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "2700 ohm") != NULL, "left: back a value");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(lit(&ui, "Start") && sweeps_asked == 0, "press: on to Start, still nothing swept");
  controls_event(&ui, jog(UI_LEFT));
  CHECK(lit(&ui, "Back"), "on the buttons, tilting moves: Back");
  controls_event(&ui, jog(UI_LEFT));
  CHECK(lit(&ui, "What") && shown(&ui, "49:1") && shown(&ui, "2700 ohm"), "left past Back: What (the first option), the picks kept");
  controls_event(&ui, jog(UI_PRESS));  // on to Ratio
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(shown(&ui, "1:1") && shown(&ui, "50 ohm, ideal"), "a new ratio starts on its ideal resistor");
  const sim_text_t *res = shown(&ui, "Resistor");
  if (res) controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = res->x + 2, .y = res->y + 2});
  CHECK(lit(&ui, "Resistor") && shown(&ui, "47 ohm"), "a tap on an option steps it forward");
  CHECK(sweeps_asked == 0, "still nothing swept");
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_PRESS));  // Back
  CHECK(ui.screen == SCREEN_HOME && lit(&ui, "Test balun"), "Back: Home, on Test balun");
  CHECK(stops == 0 && sweeps_asked == 0, "the setup neither sweeps nor stops");
}

static void start_sweeps_hf_wide_and_the_bands_read_their_middles(void) {
  ui_state_t ui = started(3, 0);  // 49:1, 2450 (three steps from 1:1)
  CHECK(ui.screen == SCREEN_TRANSFORMER && strcmp(swept, "1800000-54000000") == 0, "Start: 1.8-54 MHz, got %s", swept);
  CHECK(shown(&ui, "49:1, 2450 ohm") && shown(&ui, "Sweeping"), "its title, waiting");
  uint32_t start, stop;
  CHECK(controls_sweep_range(&ui, &start, &stop) && start == 1800000 && stop == 54000000, "the range that's ours");
  sweep(&ui, ramp);
  // The app's points: 160m 0, 80m 4, 40m 10, 30m 16, 20m 24, 17m 31, 15m 37, 12m 44, 10m 52, 6m 96.
  static const char *const want[] = {"1.00", "1.08", "1.20", "1.32", "1.48", "1.62", "1.74", "1.88", "2.04", "2.92"};
  for (unsigned b = 0; b < 10; b++) {
    const sim_text_t *t = shown(&ui, want[b]);
    CHECK(t && color_in(t, b < 8 ? COLOR_GOOD : COLOR_POOR) > 0, "band %u: %s, %s", b, want[b], b < 8 ? "green" : "red");
  }
  CHECK(shown(&ui, "60m") == NULL && shown(&ui, "6m") != NULL, "no 60 m, as the app");
  CHECK(shown(&ui, "SWR 2 or under: 8 of 10") != NULL, "the summary");
  CHECK(shown(&ui, "Sweeping") == NULL, "no longer waiting");
  CHECK(shown(&ui, "Keep the resistor's leads short") != NULL, "2450 ohms: short leads");
  CHECK(shown(&ui, "A perfect one reads 1.00") == NULL, "the ideal resistor: no perfect-reads note");
  sweep(&ui, nothing);
  CHECK(shown(&ui, "Nothing on the output?") && shown(&ui, ">10"), "every point over 10: nothing on the output");
  sweep(&ui, unread);
  CHECK(shown(&ui, "--") && shown(&ui, "SWR 2 or under: 9 of 10"), "no reading at 10 m: --, not counted");
  controls_sweep(&ui, NULL, 0);
  CHECK(shown(&ui, "SWR 2 or under: 9 of 10") != NULL, "an unfinished sweep changes nothing");
  sweep(&ui, two_at_160m);
  const sim_text_t *two = shown(&ui, "2.00");
  CHECK(two && color_in(two, COLOR_GOOD) > 0 && shown(&ui, "SWR 2 or under: 1 of 10"), "2.00 exactly: green, counted");
  sweep(&ui, none);
  CHECK(!shown(&ui, "Nothing on the output?") && shown(&ui, "SWR 2 or under: 0 of 10"),
        "no readings at all: not 'nothing on the output' (the app: only SWR over 10 everywhere)");
}

static void the_notes(void) {
  ui_state_t ui = started(3, 1);  // 49:1, 2200: a perfect one reads 1.114 (the app)
  sweep(&ui, ramp);
  CHECK(shown(&ui, "A perfect one reads 1.11") && shown(&ui, "Keep the resistor's leads short"), "2200: both notes");
  ui = started(1, 1);  // 4:1, 180: 1.111
  sweep(&ui, ramp);
  CHECK(shown(&ui, "A perfect one reads 1.11") && !shown(&ui, "Keep the resistor's leads short"), "180: under 1000, no leads note");
  ui = started(0, 2);  // 1:1, 51: 1.02
  sweep(&ui, ramp);
  CHECK(shown(&ui, "A perfect one reads 1.02") != NULL, "51 on a 1:1: 1.02");
  ui = started(2, 0);  // 9:1, 450
  sweep(&ui, ramp);
  CHECK(!shown(&ui, "A perfect one reads 1.00") && !shown(&ui, "Keep the resistor's leads short"), "450 ideal: no notes");
  CHECK(transformer_ideal_swr(49, 2700) > 1.10f && transformer_ideal_swr(49, 2700) < 1.104f, "2700 on 49:1: 1.102 (the app)");
}

// Back stops the sweep: a wide sweep never carries on after the test.
static void leaving_stops_the_sweep(void) {
  ui_state_t ui = started(0, 0);
  sweep(&ui, ramp);
  CHECK(stops == 0, "sweeping while shown");
  controls_event(&ui, jog(UI_PRESS));  // Back is the only button, focused
  CHECK(ui.screen == SCREEN_TRANSFORMER_SETUP && stops == 1 && lit(&ui, "What"), "Back: the setup on What, the sweep stopped");
  uint32_t start, stop;
  CHECK(!controls_sweep_range(&ui, &start, &stop), "no range is ours on the setup");
  sweep(&ui, nothing);  // a late sweep: ignored
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));  // What -> Ratio -> Resistor -> Start, and Start again
  CHECK(ui.screen == SCREEN_TRANSFORMER && shown(&ui, "Sweeping") != NULL, "Start again: waiting, the old result gone");
  ui = started(0, 0);
  const sim_text_t *back = shown(&ui, "Back");
  if (back) controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = back->x + 2, .y = back->y + 2});
  CHECK(ui.screen == SCREEN_TRANSFORMER_SETUP && stops == 1, "Back by touch stops it too");
}

static color_t pixels[SCREEN_H][SCREEN_W];
static void keep_pixels(void) { for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) pixels[y][x] = sim_pixel(x, y); }
static unsigned pixels_changed(void) {
  unsigned n = 0;
  for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) n += pixels[y][x] != sim_pixel(x, y);
  return n;
}

static float wobble(unsigned i) { return 1.5f + 0.01f * (float)(i % 7); }

static void updates_end_up_as_a_full_redraw(void) {
  static transformer_view_t on_lcd;
  ui_state_t ui = started(3, 1);
  sim_clear();
  draw_transformer_update(&ui, &on_lcd, false);
  keep_pixels();
  sim_clear_texts();
  draw_transformer_update(&ui, &on_lcd, true);
  CHECK(pixels_changed() == 0 && sim_text_count() == 0, "nothing new: nothing drawn");
  float (*const steps[])(unsigned) = {ramp, ramp, wobble, nothing, unread, ramp};
  for (unsigned s = 0; s < sizeof steps / sizeof steps[0]; s++) {
    sweep(&ui, steps[s]);
    sim_clear_texts();
    draw_transformer_update(&ui, &on_lcd, true);
    CHECK(s != 1 || sim_text_count() == 0, "the same sweep again: nothing redrawn");
    keep_pixels();
    sim_clear();
    draw_transformer(&ui);
    CHECK(pixels_changed() == 0, "step %u: the update matches a full redraw (%u pixels differ)", s, pixels_changed());
    sim_clear();
    draw_transformer(&ui);
  }
}

int main(void) {
  home_opens_the_setup_and_the_jog_turns_its_options();
  start_sweeps_hf_wide_and_the_bands_read_their_middles();
  the_notes();
  leaving_stops_the_sweep();
  updates_end_up_as_a_full_redraw();
  if (failures) { printf("FAILED\n"); return 1; }
  printf("ok: transformer tests\n");
  return 0;
}
