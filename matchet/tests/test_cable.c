/*
 * The cable check (Radio repo, matchet/docs/plans/handheld-ui.md, Cable check criteria 1-7):
 *   make -C matchet cable-test
 * Expected sweeps, lengths, ends and losses are the app's cable.py on the same synthetic sweeps (2026-12-14).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/cable.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/ui.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t swept_start, swept_stop;
static unsigned sweeps_asked, stops;
static void fake_sweep(uint32_t start, uint32_t stop) { swept_start = start; swept_stop = stop; sweeps_asked++; }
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

static bool lit(const ui_state_t *ui, const char *label) {
  const sim_text_t *t = shown(ui, label);
  return t && sim_pixel(t->x - 2, t->y + 1) == COLOR_SELECTED;
}

// The coax list, in order, and the longest cables offered.
enum { RG58, RG213, RG8X, LMR240, LMR400 };
enum { FT25, FT50, FT100, FT200 };

static ui_state_t setup(void) {
  ui_state_t ui;
  sweeps_asked = stops = 0;
  controls_init(&ui, &ops);
  for (int i = 0; i < 3; i++) controls_event(&ui, jog(UI_RIGHT));  // Home: Cable check, the fourth
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

// Knob style: the coax `coax` steps on, press, the longest `longest` steps on, press (Start), press.
static ui_state_t started(unsigned coax, unsigned longest) {
  ui_state_t ui = setup();
  for (unsigned i = 0; i < coax; i++) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  for (unsigned i = 0; i < longest; i++) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

// A sweep of the range asked for: a cable `meters` long at velocity factor `vf`, open or shorted, with
// one-way loss `loss_db` (the app's test sweeps); `wobble` adds +-0.4 rad, `magnitude` overrides |S11|.
static void sweep(ui_state_t *ui, double meters, double vf, bool open, double loss_db, bool wobble, double magnitude) {
  static float g[101][2];
  const double c = 299792458.0, a = magnitude > 0 ? magnitude : pow(10.0, -2.0 * loss_db / 20.0);
  const double pi = 3.14159265358979323846;  // not M_PI: strict C11 on Linux (glibc) doesn't define it
  for (unsigned i = 0; i < 101; i++) {
    const double f = swept_start + (double)(swept_stop - swept_start) * i / 100.0;
    double ph = -4.0 * pi * f * meters / (vf * c) + (wobble ? (i % 2 ? -0.4 : 0.4) : 0.0);
    if (!open) ph += pi;
    g[i][0] = (float)(a * cos(ph));
    g[i][1] = (float)(a * sin(ph));
  }
  controls_sweep(ui, (const float (*)[2])g, 101);
}

static void home_has_cable_check_and_the_setup_turns_like_a_knob(void) {
  ui_state_t ui;
  controls_init(&ui, &ops);
  const sim_text_t *t = shown(&ui, "Test transformer"), *c = shown(&ui, "Cable check");
  CHECK(t && c && t->y < c->y, "Cable check under Test transformer");
  controls_init(&ui, NULL);
  CHECK(!shown(&ui, "Cable check"), "no sweeps: no Cable check");
  ui = setup();
  CHECK(ui.screen == SCREEN_CABLE_SETUP && shown(&ui, "RG-58 0.66") && shown(&ui, "50 ft"), "RG-58 and 50 ft first");
  CHECK(shown(&ui, "Take the antenna off the") && shown(&ui, "open or shorted."), "what to connect");
  // No restricted-band lines: no antenna is on, the sweep goes into a dead-end cable (user, 2026-12-14).
  CHECK(!shown(&ui, "47 CFR 15.205(a): keep it brief") && !shown(&ui, "restricted bands."), "no restricted-band warning");
  CHECK(lit(&ui, "Coax"), "Coax lit");
  static const char *const coax[] = {"RG-213 0.66", "RG-8X 9258 0.82", "LMR-240 0.84", "LMR-400 0.85", "RG-58 0.66"};
  for (unsigned i = 0; i < 5; i++) { controls_event(&ui, jog(UI_RIGHT)); CHECK(shown(&ui, coax[i]) != NULL, "coax %u: %s", i, coax[i]); }
  controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "LMR-400 0.85") != NULL, "left: back a coax (wraps)");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(lit(&ui, "Longest"), "press: on to Longest");
  static const char *const ft[] = {"100 ft", "200 ft", "25 ft", "50 ft"};
  for (unsigned i = 0; i < 4; i++) { controls_event(&ui, jog(UI_RIGHT)); CHECK(shown(&ui, ft[i]) != NULL, "longest %u: %s", i, ft[i]); }
  controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "25 ft") && shown(&ui, "LMR-400 0.85"), "left: 25 ft, the coax kept");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(lit(&ui, "Start") && sweeps_asked == 0, "press: Start lit, nothing swept");
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));
  CHECK(lit(&ui, "Coax"), "left past Back: Coax");
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_PRESS));  // Back
  CHECK(ui.screen == SCREEN_HOME && lit(&ui, "Cable check") && sweeps_asked == 0 && stops == 0, "Back: Home, on Cable check");
}

// The sweep, as the app's sweep_for (start, stop).
static void the_sweep_is_the_apps(void) {
  static const struct { unsigned coax, longest; uint32_t stop; } want[] = {
    {RG58, FT25, 200000000}, {RG58, FT50, 200000000}, {RG58, FT100, 130831379}, {RG58, FT200, 65915690},
    {RG8X, FT50, 200000000}, {LMR400, FT200, 84603540}, {LMR240, FT100, 166239937},
  };
  for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++) {
    ui_state_t ui = started(want[i].coax, (want[i].longest + 3) % 4);  // the list starts on 50 ft
    CHECK(ui.screen == SCREEN_CABLE && swept_start == 1000000 && swept_stop == want[i].stop,
          "case %u: 1 MHz to %u, got %u-%u", i, (unsigned)want[i].stop, (unsigned)swept_start, (unsigned)swept_stop);
    uint32_t s, e;
    CHECK(controls_sweep_range(&ui, &s, &e) && s == swept_start && e == swept_stop, "case %u: the range that's ours", i);
  }
}

// The results, as the app's analyze.
static void the_results_are_the_apps(void) {
  ui_state_t ui = started(RG58, 0);  // RG-58, 50 ft
  CHECK(shown(&ui, "Sweeping") && shown(&ui, "RG-58, VF 0.66"), "waiting, titled");
  // A longer cable aliases into a short one, clean (the simulator's 400 m read 7.5 ft): the limit is shown,
  // as the app's last report line ("Measurable up to ... with this sweep").
  const sim_text_t *limit = shown(&ui, "to 50 ft");
  CHECK(limit && limit->x + limit->w <= SCREEN_W && limit->y < 20, "the sweep's limit on the title line");
  sweep(&ui, 10.0, 0.66, true, 0.5, false, 0);  // the app: open, 10.0 m, 32.81 ft, 0.50 dB at 7/14/28/50
  CHECK(shown(&ui, "Far end: open") && shown(&ui, "32.8") && shown(&ui, "ft") && shown(&ui, "10.00 m"), "open, 32.8 ft");
  static const char *const mhz[] = {"7 MHz", "14 MHz", "28 MHz", "50 MHz"};
  for (unsigned i = 0; i < 4; i++) CHECK(shown(&ui, mhz[i]) != NULL, "loss at %s", mhz[i]);
  const sim_text_t *db = shown(&ui, "0.50 dB");
  CHECK(db != NULL && shown(&ui, "Loss, one way:"), "0.50 dB one way");
  CHECK(!shown(&ui, "Rough: not a clean open/short"), "a clean sweep: no warning");
  sweep(&ui, 10.0, 0.66, false, 0.5, false, 0);
  CHECK(shown(&ui, "Far end: short") && shown(&ui, "32.8"), "shorted: short, the same length");
  sweep(&ui, 10.0, 0.66, true, 0.5, true, 0);  // the app: open, 32.81 ft, not clean
  CHECK(shown(&ui, "Far end: open") && shown(&ui, "32.8") && shown(&ui, "Rough: not a clean open/short"), "rough");
  sweep(&ui, 10.0, 0.66, true, 0, false, 0.1);  // |S11| 0.1: the app's matched
  CHECK(shown(&ui, "No echo from the far end") && !shown(&ui, "32.8") && !shown(&ui, "ft"), "no echo: no length");
  ui = started(LMR400, 2);  // LMR-400, 200 ft: the app: short, 45.0 m, 147.64 ft, 1.20 dB
  sweep(&ui, 45.0, 0.85, false, 1.2, false, 0);
  CHECK(shown(&ui, "Far end: short") && shown(&ui, "147.6") && shown(&ui, "45.00 m") && shown(&ui, "1.20 dB"), "LMR-400 45 m");
  ui = started(RG8X, 1);  // RG-8X, 100 ft: the app: open, 20.0 m, 65.62 ft, 0.30 dB
  sweep(&ui, 20.0, 0.82, true, 0.3, false, 0);
  CHECK(shown(&ui, "65.6") && shown(&ui, "20.00 m") && shown(&ui, "0.30 dB"), "RG-8X 20 m");
  ui = started(RG58, 3);  // 25 ft, a 40 m cable: the app can't measure (and its far end then means nothing)
  sweep(&ui, 40.0, 0.66, true, 0.5, false, 0);
  CHECK(shown(&ui, "Couldn't measure:") && shown(&ui, "longer than 25 ft?"), "too long");
  CHECK(!shown(&ui, "Far end: open") && !shown(&ui, "Far end: short") && !shown(&ui, "ft"), "no end, no length");
  static float bad[101][2];
  for (unsigned i = 0; i < 101; i++) { bad[i][0] = NAN; bad[i][1] = 0; }
  controls_sweep(&ui, (const float (*)[2])bad, 101);
  CHECK(shown(&ui, "No reading") != NULL, "a sweep with no readings");
  controls_sweep(&ui, NULL, 0);
  CHECK(shown(&ui, "No reading") != NULL, "an unfinished sweep changes nothing");
}

static void leaving_stops_the_sweep(void) {
  ui_state_t ui = started(RG58, 0);
  sweep(&ui, 10.0, 0.66, true, 0.5, false, 0);
  controls_event(&ui, jog(UI_PRESS));  // Back, the only button
  CHECK(ui.screen == SCREEN_CABLE_SETUP && stops == 1 && lit(&ui, "Coax"), "Back: the setup on Coax, stopped");
  uint32_t s, e;
  CHECK(!controls_sweep_range(&ui, &s, &e), "no range is ours on the setup");
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CABLE && shown(&ui, "Sweeping") && sweeps_asked == 2, "Start again: waiting, the old result gone");
}

static color_t pixels[SCREEN_H][SCREEN_W];
static void keep_pixels(void) { for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) pixels[y][x] = sim_pixel(x, y); }
static unsigned pixels_changed(void) {
  unsigned n = 0;
  for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) n += pixels[y][x] != sim_pixel(x, y);
  return n;
}

static void updates_end_up_as_a_full_redraw(void) {
  static cable_view_t on_lcd;
  ui_state_t ui = started(RG58, 0);
  sim_clear();
  draw_cable_update(&ui, &on_lcd, false);
  keep_pixels();
  sim_clear_texts();
  draw_cable_update(&ui, &on_lcd, true);
  CHECK(pixels_changed() == 0 && sim_text_count() == 0, "nothing new: nothing drawn");
  static const struct { double m; bool open, wobble; double mag, loss; } steps[] = {
    {10, true, false, 0, 0.5}, {10, true, false, 0, 0.5}, {10.3, false, false, 0, 0.7}, {10, true, true, 0, 0.5},
    {10, true, false, 0.1, 0}, {40, true, false, 0, 0.5}, {12, true, false, 0, 0.5},
  };
  for (unsigned s = 0; s < sizeof steps / sizeof steps[0]; s++) {
    sweep(&ui, steps[s].m, 0.66, steps[s].open, steps[s].loss, steps[s].wobble, steps[s].mag);
    sim_clear_texts();
    draw_cable_update(&ui, &on_lcd, true);
    CHECK(s != 1 || sim_text_count() == 0, "the same sweep again: nothing redrawn");
    keep_pixels();
    sim_clear();
    draw_cable(&ui);
    CHECK(pixels_changed() == 0, "step %u: the update matches a full redraw (%u pixels differ)", s, pixels_changed());
    sim_clear();
    draw_cable(&ui);
  }
}

int main(void) {
  home_has_cable_check_and_the_setup_turns_like_a_knob();
  the_sweep_is_the_apps();
  the_results_are_the_apps();
  leaving_stops_the_sweep();
  updates_end_up_as_a_full_redraw();
  if (failures) { printf("FAILED\n"); return 1; }
  printf("ok: cable tests\n");
  return 0;
}
