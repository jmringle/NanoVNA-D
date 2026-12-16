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
enum { RG58, RG213, RG8X, LMR240, LMR400, RG316 };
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
  const sim_text_t *t = shown(&ui, "Test balun"), *c = shown(&ui, "Cable check");
  CHECK(t && c && t->y < c->y, "Cable check under Test transformer");
  controls_init(&ui, NULL);
  CHECK(!shown(&ui, "Cable check"), "no sweeps: no Cable check");
  ui = setup();
  CHECK(ui.screen == SCREEN_CABLE_SETUP && shown(&ui, "RG-58 0.66") && shown(&ui, "50 ft"), "RG-58 and 50 ft first");
  CHECK(shown(&ui, "Take the antenna off the") && shown(&ui, "open or shorted."), "what to connect");
  // No restricted-band lines: no antenna is on, the sweep goes into a dead-end cable (user, 2026-12-14).
  CHECK(!shown(&ui, "47 CFR 15.205(a): keep it brief") && !shown(&ui, "restricted bands."), "no restricted-band warning");
  CHECK(lit(&ui, "Coax"), "Coax lit");
  static const char *const coax[] = {"RG-213 0.66", "RG-8X 9258 0.82", "LMR-240 0.84", "LMR-400 0.85", "RG-316 0.69",
                                     "RG-58 0.66"};
  for (unsigned i = 0; i < 6; i++) { controls_event(&ui, jog(UI_RIGHT)); CHECK(shown(&ui, coax[i]) != NULL, "coax %u: %s", i, coax[i]); }
  controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "RG-316 0.69") != NULL, "left: back a coax (wraps)");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(lit(&ui, "Longest"), "press: on to Longest");
  static const char *const ft[] = {"100 ft", "200 ft", "25 ft", "50 ft"};
  for (unsigned i = 0; i < 4; i++) { controls_event(&ui, jog(UI_RIGHT)); CHECK(shown(&ui, ft[i]) != NULL, "longest %u: %s", i, ft[i]); }
  controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "25 ft") && shown(&ui, "RG-316 0.69"), "left: 25 ft, the coax kept");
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
    {RG316, FT100, 136732806}, {RG316, FT200, 68866403},  // RG-316 (user 2026-12-16): the app's sweep_for at 0.69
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
  const sim_text_t *limit = shown(&ui, "max 50 ft");  // review 2026-12-16: "to 50 ft" alone was unclear
  CHECK(limit && limit->x + limit->w <= SCREEN_W && limit->y < 20, "the sweep's limit on the title line");
  // Review 2026-12-16: before the first reading it showed 0.00 dB at every frequency, like a result
  CHECK(!shown(&ui, "0.00 dB") && !shown(&ui, "Loss, one way:"), "no losses before anything is measured");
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

// Distance to fault (criteria: the plan's Distance to fault). A sweep of several echoes: amplitude, meters, VF.
typedef struct { double a, meters, vf; } part_t;
static void sweep_parts(ui_state_t *ui, const part_t *parts, unsigned n) {
  static float g[101][2];
  const double c = 299792458.0, pi = 3.14159265358979323846;
  for (unsigned i = 0; i < 101; i++) {
    const double f = swept_start + (double)(swept_stop - swept_start) * i / 100.0;
    double re = 0, im = 0;
    for (unsigned k = 0; k < n; k++) {
      const double ph = -4.0 * pi * f * parts[k].meters / (parts[k].vf * c);
      re += parts[k].a * cos(ph);
      im += parts[k].a * sin(ph);
    }
    g[i][0] = (float)re;
    g[i][1] = (float)im;
  }
  controls_sweep(ui, (const float (*)[2])g, 101);
}

// The app's fault.py with GRID = 200, on the same sweeps (2026-12-14): column, dB, label.
typedef struct { unsigned column; double db; unsigned label; } want_t;
static void echoes_are(const ui_state_t *ui, const want_t *want, unsigned n, const char *what) {
  uint8_t plot[ECHO_COLUMNS];
  echo_t got[ECHO_MOST];
  const cable_t *c = &ui->cable;
  const uint32_t end_mm = c->end == CABLE_OPEN || c->end == CABLE_SHORT ? c->length_mm : 0;
  const unsigned found = cable_echoes((const float (*)[2])ui->tune.gamma, ui->tune.count, CABLE_START,
                                      cable_stop(c->coax, c->longest), cable_vf(c->coax),
                                      cable_longest_ft(c->longest), end_mm, plot, got);
  CHECK(found == n, "%s: %u echoes, got %u", what, n, found);
  for (unsigned i = 0; i < n && i < found; i++) {
    CHECK(got[i].column == want[i].column, "%s echo %u: column %u, got %u", what, i, want[i].column, got[i].column);
    CHECK(fabs(got[i].tenths_db / 10.0 - want[i].db) <= 0.2, "%s echo %u: %.2f dB, got %.1f", what, i, want[i].db,
          got[i].tenths_db / 10.0);
    CHECK(got[i].label == want[i].label, "%s echo %u: label %u, got %u", what, i, want[i].label, got[i].label);
  }
}

static void echoes_open(ui_state_t *ui) {
  controls_event(ui, jog(UI_RIGHT));  // Back -> Echoes
  controls_event(ui, jog(UI_PRESS));
}

static void distance_to_fault_is_the_apps(void) {
  ui_state_t ui = started(RG58, 0);  // RG-58, 50 ft
  const part_t open10[] = {{0.89, 10.0, 0.66}};
  sweep_parts(&ui, open10, 1);
  CHECK(lit(&ui, "Back") && shown(&ui, "Echoes"), "the result: Back lit, an Echoes button");
  echoes_open(&ui);
  CHECK(ui.screen == SCREEN_CABLE && ui.cable.echoes && shown(&ui, "Length") && lit(&ui, "Length"), "Echoes: the echo view");
  CHECK(shown(&ui, "Echoes, dB") && shown(&ui, "Resolution 3.3 ft") && shown(&ui, "to 50 ft"),
        "titled with the axis's unit, resolution 3.26 ft spelled out, axis to 50 ft");
  CHECK(shown(&ui, "32.9 ft") && shown(&ui, "-1.0 dB") && shown(&ui, "far end"), "the far end: 32.9 ft, -1.0 dB");
  echoes_are(&ui, (const want_t[]){{131, -1.04, ECHO_FAR_END}}, 1, "open 10 m");
  const part_t short10[] = {{-0.89, 10.0, 0.66}};
  sweep_parts(&ui, short10, 1);
  echoes_are(&ui, (const want_t[]){{131, -1.04, ECHO_FAR_END}}, 1, "shorted 10 m");
  const part_t fault4[] = {{0.3, 4.0, 0.66}, {0.8, 10.0, 0.66}};
  sweep_parts(&ui, fault4, 2);
  echoes_are(&ui, (const want_t[]){{131, -1.96, ECHO_FAR_END}, {52, -10.47, ECHO_PARTWAY}}, 2, "a fault at 4 m");
  CHECK(shown(&ui, "13.1 ft") && shown(&ui, "partway"), "the fault listed: 13.1 ft, partway");
  const sim_text_t *far = shown(&ui, "32.9 ft"), *mid = shown(&ui, "13.1 ft");
  CHECK(far && mid && far->y < mid->y, "biggest first");
  const part_t matched6[] = {{0.05, 10.0, 0.66}, {0.25, 6.0, 0.66}};
  sweep_parts(&ui, matched6, 2);  // |S11| under 0.5 at 1 MHz: no length, so no far end named
  echoes_are(&ui, (const want_t[]){{78, -12.06, ECHO_PARTWAY}, {131, -26.05, ECHO_PARTWAY}}, 2, "a load, a fault at 6 m");
  static float bad[101][2];
  for (unsigned i = 0; i < 101; i++) { bad[i][0] = NAN; bad[i][1] = 0; }
  controls_sweep(&ui, (const float (*)[2])bad, 101);
  CHECK(shown(&ui, "No reading") && !shown(&ui, "far end"), "no reading: no echoes");
  controls_event(&ui, jog(UI_PRESS));  // Length
  CHECK(!ui.cable.echoes && lit(&ui, "Echoes") && shown(&ui, "No reading"), "Length: back to the length view, Echoes lit");
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CABLE_SETUP && stops == 1, "Back still stops the sweep");
  ui = started(LMR400, 2);  // LMR-400, 200 ft
  const part_t lmr45[] = {{-0.75, 45.0, 0.85}};
  sweep_parts(&ui, lmr45, 1);
  echoes_are(&ui, (const want_t[]){{147, -2.50, ECHO_FAR_END}}, 1, "LMR-400 45 m");
  echoes_open(&ui);
  CHECK(shown(&ui, "147.7 ft") && shown(&ui, "Resolution 10.0 ft") && shown(&ui, "to 200 ft"), "147.7 ft, resolution 10.0 ft");
  const sim_text_t *back = shown(&ui, "Back");
  if (back) controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = back->x + 2, .y = back->y + 2});
  CHECK(ui.screen == SCREEN_CABLE_SETUP, "Back by touch");
  for (int i = 0; i < 3; i++) controls_event(&ui, jog(UI_PRESS));  // Coax -> Longest -> Start, and Start
  CHECK(ui.screen == SCREEN_CABLE && !ui.cable.echoes && lit(&ui, "Back"), "the next result starts on the length, Back lit");
}

static color_t pixels[SCREEN_H][SCREEN_W];
static void keep_pixels(void) { for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) pixels[y][x] = sim_pixel(x, y); }
static unsigned pixels_changed(void) {
  unsigned n = 0;
  for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) n += pixels[y][x] != sim_pixel(x, y);
  return n;
}

static void updates_end_up_as_a_full_redraw(void) {
  static cable_shown_t on_lcd;
  ui_state_t ui = started(RG58, 0);
  sim_clear();
  draw_cable_update(&ui, &on_lcd, false);
  keep_pixels();
  sim_clear_texts();
  draw_cable_update(&ui, &on_lcd, true);
  CHECK(pixels_changed() == 0 && sim_text_count() == 0, "nothing new: nothing drawn");
  for (int view = 0; view < 2; view++) {
  if (view) { controls_event(&ui, jog(UI_RIGHT)); controls_event(&ui, jog(UI_PRESS)); }  // the echo view too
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
    CHECK(pixels_changed() == 0, "view %d step %u: the update matches a full redraw (%u pixels differ)", view, s,
          pixels_changed());
    sim_clear();
    draw_cable(&ui);
  }
  }
}

// An echo can drop off the list with its column unchanged: a bigger one elsewhere moves the cut-off (the
// biggest - 25 dB). Its column must turn from listed (orange) to plain.
static void an_echo_leaving_the_list_is_redrawn(void) {
  static cable_shown_t on_lcd;
  ui_state_t ui = started(RG58, 0);
  echoes_open(&ui);
  const part_t weak_end[] = {{0.03, 4.0, 0.66}, {0.25, 10.0, 0.66}};   // the fault about 20 dB under the end
  const part_t strong_end[] = {{0.03, 4.0, 0.66}, {0.89, 10.0, 0.66}}; // about 30 dB under: off the list
  sweep_parts(&ui, weak_end, 2);
  sim_clear();
  draw_cable_update(&ui, &on_lcd, false);
  CHECK(shown(&ui, "13.1 ft") != NULL, "the fault listed beside a weak far end");
  sim_clear();
  draw_cable_update(&ui, &on_lcd, false);
  sweep_parts(&ui, strong_end, 2);
  draw_cable_update(&ui, &on_lcd, true);
  keep_pixels();
  sim_clear();
  draw_cable(&ui);
  CHECK(!shown(&ui, "13.1 ft"), "off the list beside a strong far end");
  sim_clear();
  draw_cable(&ui);
  CHECK(pixels_changed() == 0, "the update matches a full redraw (%u pixels differ)", pixels_changed());
}

// Every coax and longest cable: the title line's two ends never touch (review 2026-12-16 longer labels).
static void the_title_lines_never_overlap(void) {
  for (unsigned coax = 0; coax < CABLE_COAXES; coax++)
    for (unsigned longest = 0; longest < CABLE_LONGESTS; longest++) {
      ui_state_t ui = started(coax, longest);
      char limit[16];
      snprintf(limit, sizeof limit, "max %u ft", (unsigned)cable_longest_ft(longest));
      const sim_text_t *right = shown(&ui, limit), *left = NULL;
      for (unsigned i = 0; i < sim_text_count(); i++)
        if (sim_texts()[i].y < 20 && sim_texts()[i].x < 10) left = &sim_texts()[i];
      CHECK(right && left && left->x + left->w + 6 <= right->x, "coax %u, longest %u: %s clear of the title", coax, longest, limit);
      echoes_open(&ui);
      const sim_text_t *res = NULL, *title = shown(&ui, "Echoes, dB");
      for (unsigned i = 0; i < sim_text_count(); i++)
        if (strncmp(sim_texts()[i].text, "Resolution ", 11) == 0) res = &sim_texts()[i];
      CHECK(res && title && title->x + title->w + 6 <= res->x && res->x + res->w <= SCREEN_W,
            "coax %u, longest %u: the resolution clear of the title", coax, longest);
    }
}

int main(void) {
  home_has_cable_check_and_the_setup_turns_like_a_knob();
  the_sweep_is_the_apps();
  the_results_are_the_apps();
  leaving_stops_the_sweep();
  distance_to_fault_is_the_apps();
  updates_end_up_as_a_full_redraw();
  an_echo_leaving_the_list_is_redrawn();
  the_title_lines_never_overlap();
  if (failures) { printf("FAILED\n"); return 1; }
  printf("ok: cable tests\n");
  return 0;
}
