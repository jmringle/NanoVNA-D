/*
 * Charts (Radio repo, matchet/docs/plans/handheld-ui.md, Charts criteria 1-10):
 *   make -C matchet chart-test
 * Sweeps come in through controls_sweep as S11 (gamma), as the NanoVNA sends them after each one finishes.
 * Worked example: 40m sweeps 6785500-7514500 Hz in 101 points, 7290 Hz apart; point 50 is 7.15 MHz.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/tune.h"
#include "../ui/ui.h"
#include "../ui/cal_ranges.h"
#include "../tables.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static char swept[48];
static void fake_sweep(uint32_t start, uint32_t stop) { snprintf(swept, sizeof swept, "%u-%u", (unsigned)start, (unsigned)stop); }
static const nanovna_ops_t ops = {.tune = fake_sweep};

static ui_event_t jog(ui_event_kind_t kind) { return (ui_event_t){.kind = kind}; }
static ui_event_t tap(const sim_text_t *t) { return (ui_event_t){.kind = UI_TOUCH, .x = t->x + 2, .y = t->y + 2}; }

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

// Every point the same gamma.
static void sweep_all(ui_state_t *ui, float re, float im) {
  static float g[101][2];
  for (int i = 0; i < 101; i++) { g[i][0] = re; g[i][1] = im; }
  controls_sweep(ui, (const float (*)[2])g, 101);
}

static unsigned sim_pixel_count_in(int x0, int y0, int w, int h, color_t c) {
  unsigned n = 0;
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) n += sim_pixel(x, y) == c;
  return n;
}

// A V-shaped sweep, lowest (1.1) at point `dip`, rising 0.1 a point; resistive, so each SWR is exact.
static void sweep_dip(ui_state_t *ui, int dip) {
  static float g[101][2];
  for (int i = 0; i < 101; i++) {
    const float s = 1.1f + 0.1f * (float)abs(i - dip);
    g[i][0] = (s - 1.0f) / (s + 1.0f);
    g[i][1] = 0;
  }
  controls_sweep(ui, (const float (*)[2])g, 101);
}

static bool near(int got, int want) { return got >= want - 1 && got <= want + 1; }

static void the_mapping(void) {
  CHECK(chart_swr_y(1.0f, 5) == CHART_BOTTOM, "SWR 1 at the bottom: %d", chart_swr_y(1.0f, 5));
  CHECK(chart_swr_y(5.0f, 5) == CHART_TOP, "SWR 5 at the top of a 5 scale: %d", chart_swr_y(5.0f, 5));
  CHECK(chart_swr_y(3.0f, 5) == (CHART_TOP + CHART_BOTTOM) / 2, "SWR 3 halfway: %d", chart_swr_y(3.0f, 5));
  CHECK(chart_swr_y(10.0f, 10) == CHART_TOP && chart_swr_y(2.0f, 3) == (CHART_TOP + CHART_BOTTOM) / 2, "other scales");
  CHECK(chart_swr_y(40.0f, 10) == CHART_TOP && chart_swr_y(TUNE_OFF_SCALE, 3) == CHART_TOP, "higher: clipped at the top");
  CHECK(chart_swr_y(TUNE_NO_READING, 5) < 0, "no reading: no point");
  const unsigned m40 = preset_index("40m");
  CHECK(chart_band_x(m40, 7000000) == CHART_LEFT && chart_band_x(m40, 7300000) == CHART_RIGHT, "the band across, edge to edge");
  CHECK(chart_band_x(m40, 7150000) == (CHART_LEFT + CHART_RIGHT) / 2, "mid-band in the middle");
  CHECK(chart_band_x(m40, 6785500) == CHART_LEFT && chart_band_x(m40, 7514500) == CHART_RIGHT, "outside: held at the edges");

  struct { float re, im; int x, y; } s[] = {
    {0, 0, SMITH_X, SMITH_Y},                  // 50 ohm: the middle
    {1, 0, SMITH_X + SMITH_R, SMITH_Y},        // open: right
    {-1, 0, SMITH_X - SMITH_R, SMITH_Y},       // short: left
    {0, 1, SMITH_X, SMITH_Y - SMITH_R},        // inductive: up
    {2, 0, SMITH_X + SMITH_R, SMITH_Y},        // outside the circle: on its edge
    {0, -3, SMITH_X, SMITH_Y + SMITH_R},
  };
  for (unsigned i = 0; i < sizeof s / sizeof s[0]; i++) {
    const float g[2] = {s[i].re, s[i].im};
    int x = -1, y = -1;
    CHECK(chart_smith_point(g, &x, &y) && near(x, s[i].x) && near(y, s[i].y),
          "gamma %g%+gj at %d,%d, want %d,%d", (double)s[i].re, (double)s[i].im, x, y, s[i].x, s[i].y);
  }
  const float bad[2] = {NAN, 0};
  int x, y;
  CHECK(!chart_smith_point(bad, &x, &y), "not a number: no point");
}

// The scale's top: the smallest of 3, 5 and 10 that holds the highest SWR in the band, 10 at most (user
// 2026-12-15: over 10 is irrelevant; higher clips along the top, and beyond the band may clip). Up at once; down only when the reading is clearly below the next step down (under 80% of
// it), so a reading on a boundary doesn't make the chart jump back and forth.
static void the_scale_fits_the_band(void) {
  struct { unsigned now; float high; unsigned want; } c[] = {
    {0, 1.9f, 3}, {0, 3.0f, 3}, {0, 3.01f, 5}, {0, 8.5f, 10}, {0, 24.0f, 10}, {0, TUNE_OFF_SCALE, 10},
    {0, TUNE_NO_READING, 10}, {5, TUNE_NO_READING, 5},  // no reading: keep the scale (10 before one)
    {3, 3.2f, 5},    // up at once
    {10, 4.9f, 10},  // 4.9: not under 4 (80% of 5): stays
    {10, 3.5f, 5},   // under 4: down
    {10, 1.2f, 3},   // a long way down: straight there
    {5, 2.5f, 5},    // 2.5: not under 2.4 (80% of 3): stays
  };
  for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++)
    CHECK(tune_scale(c[i].now, c[i].high) == c[i].want, "scale %u, highest %g: %u, want %u",
          c[i].now, (double)c[i].high, tune_scale(c[i].now, c[i].high), c[i].want);
  ui_state_t ui = charting("40m");
  float g[101][2];
  for (int i = 0; i < 101; i++) {  // SWR 1.2 in the band, 40 at the sweep's ends
    const bool in = i >= 30 && i <= 70;  // 7.0042 to 7.2958 MHz: the points inside 7.0-7.3
    const float swr = in ? 1.2f : 40.0f;
    g[i][0] = (swr - 1) / (swr + 1);
    g[i][1] = 0;
  }
  controls_sweep(&ui, (const float (*)[2])g, 101);
  CHECK(ui.tune.top == 3, "the band decides, not the sweep's ends: %u", ui.tune.top);
  CHECK(shown(&ui, "3") != NULL, "the top labeled");
}

// A real sweep: a 2 m rubber duck on PORT 1 of a NanoVNA-H, 2026-12-14 (S11 re, im; 139.62-149.899 MHz).
static const float duck[101][2] = {
  {-0.751228224f, -0.092852488f},
  {-0.749105088f, -0.092320784f},
  {-0.744454592f, -0.089098696f},
  {-0.745224256f, -0.089849176f},
  {-0.739163456f, -0.085956656f},
  {-0.739239168f, -0.085005384f},
  {-0.734207424f, -0.083805008f},
  {-0.732742144f, -0.082574608f},
  {-0.732909632f, -0.082380456f},
  {-0.726133696f, -0.080081064f},
  {-0.727661376f, -0.078978736f},
  {-0.721199616f, -0.077845376f},
  {-0.720478976f, -0.076061104f},
  {-0.717957824f, -0.076231960f},
  {-0.713832192f, -0.075312792f},
  {-0.715462464f, -0.074026592f},
  {-0.708715264f, -0.073896600f},
  {-0.709095680f, -0.071230472f},
  {-0.704270016f, -0.072621232f},
  {-0.702494592f, -0.070852400f},
  {-0.702628544f, -0.069806832f},
  {-0.697219776f, -0.071118160f},
  {-0.698495424f, -0.068035720f},
  {-0.692838592f, -0.070142472f},
  {-0.690801600f, -0.067238640f},
  {-0.689041408f, -0.068602128f},
  {-0.686752640f, -0.068059048f},
  {-0.686959680f, -0.064892544f},
  {-0.682007424f, -0.068005624f},
  {-0.680906112f, -0.064145028f},
  {-0.677952320f, -0.067075552f},
  {-0.675080256f, -0.064928672f},
  {-0.674248128f, -0.064139260f},
  {-0.671281728f, -0.066088760f},
  {-0.669859648f, -0.062045828f},
  {-0.667201280f, -0.065874116f},
  {-0.663469056f, -0.063324624f},
  {-0.662862144f, -0.065208608f},
  {-0.659974144f, -0.064872376f},
  {-0.657650048f, -0.062136992f},
  {-0.656383360f, -0.065787076f},
  {-0.652614272f, -0.062762044f},
  {-0.652084736f, -0.066183120f},
  {-0.647746048f, -0.066134684f},
  {-0.647353856f, -0.065939888f},
  {-0.645678144f, -0.066864140f},
  {-0.641743872f, -0.065139636f},
  {-0.642060096f, -0.068157192f},
  {-0.637439936f, -0.068309496f},
  {-0.638225728f, -0.069237704f},
  {-0.634573504f, -0.070580064f},
  {-0.632812032f, -0.069950472f},
  {-0.633264384f, -0.071626896f},
  {-0.629352256f, -0.071712864f},
  {-0.630465536f, -0.072679464f},
  {-0.627799936f, -0.075289184f},
  {-0.629764160f, -0.072743768f},
  {-0.626401024f, -0.073524728f},
  {-0.627435712f, -0.073002752f},
  {-0.625418880f, -0.074988712f},
  {-0.623720960f, -0.073286360f},
  {-0.622759552f, -0.072727320f},
  {-0.618913920f, -0.073097032f},
  {-0.618566720f, -0.072433592f},
  {-0.615291712f, -0.074589496f},
  {-0.613454976f, -0.073488256f},
  {-0.611003200f, -0.075620568f},
  {-0.607364480f, -0.076088520f},
  {-0.606084864f, -0.076370120f},
  {-0.602653248f, -0.078889424f},
  {-0.601430400f, -0.079263728f},
  {-0.600303872f, -0.082762784f},
  {-0.597170624f, -0.083165840f},
  {-0.595446080f, -0.085284208f},
  {-0.592842880f, -0.088126736f},
  {-0.591876864f, -0.089020936f},
  {-0.590566208f, -0.092730872f},
  {-0.588590848f, -0.093202776f},
  {-0.588911616f, -0.096658856f},
  {-0.586168384f, -0.098914776f},
  {-0.584917120f, -0.100479480f},
  {-0.583799808f, -0.104396272f},
  {-0.582871680f, -0.105520144f},
  {-0.583546304f, -0.108706576f},
  {-0.581497664f, -0.111017280f},
  {-0.581659520f, -0.113739576f},
  {-0.581101056f, -0.117576088f},
  {-0.580153984f, -0.119092656f},
  {-0.580933056f, -0.122628824f},
  {-0.579769856f, -0.124716392f},
  {-0.581727104f, -0.126864760f},
  {-0.580399104f, -0.130362480f},
  {-0.580676032f, -0.132924152f},
  {-0.582169856f, -0.136181584f},
  {-0.581530496f, -0.138456128f},
  {-0.583350976f, -0.140736432f},
  {-0.582837376f, -0.143738784f},
  {-0.584616192f, -0.145454512f},
  {-0.585710848f, -0.148906384f},
  {-0.585805376f, -0.151573344f},
  {-0.588309248f, -0.153961040f},
};

// The bug found on the NanoVNA: with nothing attached the scale went to its top (then 25), then with the duck (highest in
// the band 4.73) it never came down, as the firmware's -ffast-math dropped a NaN check (fast-math-test).
static void the_scale_comes_down_with_a_real_duck(void) {
  ui_state_t ui = charting("2m");
  sweep_all(&ui, 1, 0);
  CHECK(ui.tune.top == 10, "nothing attached: 10, the tallest");
  controls_sweep(&ui, duck, 101);
  CHECK(ui.tune.top == 5, "the duck, 4.73 at most in the band: 5, not %u", ui.tune.top);
}

// The detail screen's buttons, in jog order: Back, Chart, Calibrate (user 2026-12-16: one Chart button, its
// switch for Smith; Tune went, the chart shows all it did).
static cal_verdict_t measure_nothing(standard_t standard, uint32_t start, uint32_t stop) {
  (void)standard; (void)start; (void)stop;
  return MEASURED;
}
static const nanovna_ops_t ops_with_cal = {.tune = fake_sweep, .measure = measure_nothing};  // Calibrate shows too

static ui_state_t detail_of(const char *preset) {
  ui_state_t ui;
  swept[0] = 0;
  controls_init(&ui, &ops_with_cal);
  controls_event(&ui, jog(UI_PRESS));  // Home: Bands
  ui.selected = preset_index(preset);
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

static void one_chart_button_on_the_band(void) {
  ui_state_t ui = detail_of("40m");
  CHECK(shown(&ui, "Chart") != NULL, "a Chart button on the band");
  CHECK(!shown(&ui, "SWR chart") && !shown(&ui, "Smith chart") && !shown(&ui, "Tune"), "no Tune, no separate charts");
  const sim_text_t *cal = shown(&ui, "Calibrate"), *back = cal ? shown(&ui, "Back") : NULL;
  CHECK(cal && back && back->y - cal->y == 40, "Calibrate just above Back and Chart, no gap (user 2026-12-16): %d px",
        cal && back ? back->y - cal->y : -1);
  char why[160];
  CHECK(sim_check(why, sizeof why), "nothing overlaps: %s", why);
  controls_event(&ui, jog(UI_RIGHT));  // Back, Chart
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CHART && !ui.smith, "Chart opens the SWR graph");
  CHECK(strcmp(swept, "6785500-7514500") == 0, "sweeping the preset's range: %s", swept);
  controls_event(&ui, jog(UI_PRESS));  // the cursor to the buttons: Back first
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CHART && ui.smith, "its switch: the Smith chart");
  ui = detail_of("40m");
  for (int i = 0; i < 2; i++) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CAL_SLOT, "Calibrate comes after Chart: which slot for the band's own");
  ui = detail_of("40m");
  for (int i = 0; i < 9; i++) controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CAL_SLOT, "the jog stops at Calibrate");
}

static void the_band_buttons_by_touch(void) {
  ui_state_t ui = detail_of("20m");
  const sim_text_t *chart = shown(&ui, "Chart");
  if (chart) controls_event(&ui, tap(chart));
  CHECK(ui.screen == SCREEN_CHART && !ui.smith, "a tap on Chart");
  ui = detail_of("20m");
  const sim_text_t *cal = shown(&ui, "Calibrate");
  if (cal) controls_event(&ui, tap(cal));
  CHECK(ui.screen == SCREEN_CAL_SLOT, "a tap on Calibrate");
}

static void chart_opens_from_a_preset_and_sweeps_its_range(void) {
  ui_state_t ui = charting("40m");
  CHECK(ui.screen == SCREEN_CHART && !ui.smith, "Chart opens the SWR graph");
  CHECK(strcmp(swept, "6785500-7514500") == 0, "sweeps the preset's range: %s", swept);
  CHECK(shown(&ui, "40m") != NULL, "the preset's name");
  CHECK(shown(&ui, "Smith") != NULL, "the SWR graph first: the button switches to Smith");
  CHECK(shown(&ui, "Sweeping...") != NULL, "until the first sweep");
}

static void the_headline(void) {
  ui_state_t ui = charting("40m");
  sweep_all(&ui, 0.2f / 2.2f, 0);  // SWR 1.2
  const sim_text_t *best = shown(&ui, "1.20");
  CHECK(best != NULL, "the headline: lowest SWR, big");
  CHECK(best && sim_pixel_count_in(best->x, best->y, best->w, best->h, COLOR_GOOD) > 0, "1.2: green, good");
  sweep_all(&ui, 1.5f / 3.5f, 0);  // SWR 2.5
  best = shown(&ui, "2.50");
  CHECK(best && sim_pixel_count_in(best->x, best->y, best->w, best->h, COLOR_OK) > 0, "2.5: yellow, OK");
  sweep_all(&ui, 3.0f / 5.0f, 0);  // SWR 4
  best = shown(&ui, "4.00");
  CHECK(best && sim_pixel_count_in(best->x, best->y, best->w, best->h, COLOR_POOR) > 0, "4: red, poor");
  // Yellow reaches up to 4 (user 2026-12-19: most tuners match 3:1), on the number and the graph's zones
  sweep_all(&ui, 2.5f / 4.5f, 0);  // SWR 3.5
  best = shown(&ui, "3.50");
  CHECK(best && sim_pixel_count_in(best->x, best->y, best->w, best->h, COLOR_OK) > 0, "3.5: yellow now, not red");
  CHECK(sim_pixel(CHART_LEFT + 2, chart_swr_y(3.8f, ui.tune.top)) == COLOR_ZONE_OK, "3.8 is in the yellow zone");
  CHECK(sim_pixel(CHART_LEFT + 2, chart_swr_y(4.3f, ui.tune.top)) == COLOR_ZONE_POOR, "4.3 is in the red zone");
  sweep_all(&ui, 0.2f / 2.2f, 0);
  CHECK(shown(&ui, "Best SWR at 6.786 MHz") != NULL, "and where, on its own line: the first of the lowest, to the kHz");
  const sim_text_t *where = shown(&ui, "Best SWR at 6.786 MHz"), *big = shown(&ui, "1.20");
  CHECK(where && big && where->y + where->h <= big->y, "above the big value, not beside it");
  CHECK(shown(&ui, "7") != NULL && shown(&ui, "7.3") != NULL, "the band's edges labeled");
  sweep_all(&ui, 1, 0);
  CHECK(shown(&ui, "Best SWR") != NULL && shown(&ui, ">10") != NULL, "nothing attached");
  sweep_all(&ui, NAN, NAN);
  CHECK(shown(&ui, "No reading") != NULL, "none at all");
}

// A sweep that didn't finish (no points) or came back with one point: the last good one stays on the chart
// (moved from Tune's tests when Tune went, 2026-12-16).
static void a_broken_sweep_keeps_the_last_good_one(void) {
  ui_state_t ui = charting("40m");
  sweep_all(&ui, 0.2f / 2.2f, 0);  // SWR 1.20
  controls_sweep(&ui, NULL, 0);
  static const float one[1][2] = {{0.5f, 0}};
  controls_sweep(&ui, one, 1);
  CHECK(shown(&ui, "1.20") != NULL && shown(&ui, "Best SWR at 6.786 MHz") != NULL, "the last good sweep stays");
}

// Beside the big value: which way to trim, and about how much, for the antenna type picked on Chart
// (Dipole first). Resonance moves in proportion to an element's length, and a full-size quarter-wave
// element is about 234 / f(MHz) ft, so moving a dip from fd to the band's middle fm takes about
// 2808 x |1/fm - 1/fd| inches per quarter-wave element: each leg of a dipole, a vertical's one element,
// and twice that for an end-fed half-wave. Other (loaded, coiled): only the percent, |fd - fm| / fm.
// 40m's middle is 7.15 MHz; point 10 is 6.8584 MHz: 16.70 in, 4.1%. Point 90, 7.4416 MHz: 15.39 in.
static void the_trim_advice(void) {
  CHECK(tune_trim_tenths(6858400, 7000000, 7300000) == 41, "40m, dip at 6.8584 MHz: 4.1%%");
  CHECK(tune_trim_tenths(7150100, 7000000, 7300000) == 1, "a hair off: at least 0.1%%");
  CHECK(tune_trim_inch_tenths(6858400, 7000000, 7300000) == 167, "16.7 in: %u", tune_trim_inch_tenths(6858400, 7000000, 7300000));
  CHECK(tune_trim_inch_tenths(7441600, 7000000, 7300000) == 154, "15.4 in");
  CHECK(tune_trim_inch_tenths(148254360, 144000000, 148000000) == 3, "2m duck: 0.3 in");
  CHECK(tune_trim_inch_tenths(7150100, 7000000, 7300000) == 1, "a hair off: at least 0.1 in");
  struct { unsigned tenths; const char *want; } l[] = {{1, "0.1 in"}, {167, "16.7 in"}, {999, "99.9 in"}, {1000, "8.3 ft"}, {1267, "10.6 ft"}};
  for (unsigned i = 0; i < sizeof l / sizeof l[0]; i++) {
    char out[16];
    format_length(out, sizeof out, l[i].tenths);
    CHECK(strcmp(out, l[i].want) == 0, "%u tenths of an inch: \"%s\", want \"%s\"", l[i].tenths, out, l[i].want);
  }
  struct { int dip, presses; const char *way, *amount, *button; } c[] = {
    {10, 0, "Shorten about", "16.7 in/leg", "Dipole"},
    {10, 1, "Shorten about", "16.7 in", "Vertical"},
    {10, 2, "Shorten about", "33.4 in", "EFHW"},
    {10, 3, "Shorten about", "4.1%", "Other"},
    {10, 4, "Shorten about", "16.7 in/leg", "Dipole"},  // round again
    {90, 0, "Lengthen about", "15.4 in/leg", "Dipole"},
    {50, 0, "In the band", "", "Dipole"},
    {0, 0, "Shorten", "past the sweep", "Dipole"},  // the lowest is the sweep's first point: the dip is further down
    {100, 2, "Lengthen", "past the sweep", "EFHW"},
  };
  for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
    ui_state_t ui = charting("40m");
    sweep_dip(&ui, c[i].dip);
    controls_event(&ui, jog(UI_PRESS));  // cursor -> Back
    controls_event(&ui, jog(UI_RIGHT));  // the switch
    controls_event(&ui, jog(UI_RIGHT));  // the type
    for (int p = 0; p < c[i].presses; p++) controls_event(&ui, jog(UI_PRESS));
    CHECK(shown(&ui, c[i].button) != NULL, "dip %d, %d presses: the button says %s", c[i].dip, c[i].presses, c[i].button);
    CHECK(shown(&ui, c[i].way) != NULL, "dip %d, %s: \"%s\"", c[i].dip, c[i].button, c[i].way);
    CHECK(c[i].amount[0] == 0 || shown(&ui, c[i].amount) != NULL, "dip %d, %s: \"%s\"", c[i].dip, c[i].button, c[i].amount);
    const sim_text_t *way = shown(&ui, c[i].way), *big = shown(&ui, "1.10");
    CHECK(way && big && way->x >= big->x + big->w && way->y >= big->y, "beside the big value, not over it");
  }
  ui_state_t ui = charting("2m");
  controls_sweep(&ui, duck, 101);
  CHECK(shown(&ui, "Lengthen about") != NULL && shown(&ui, "1.5%") != NULL && shown(&ui, "0.3 in/leg") == NULL,
        "the real duck, 2m starting on Other: the percent only ((148.254 - 146) / 146)");
  ui.antenna[ui.selected] = ANTENNA_DIPOLE;
  CHECK(shown(&ui, "Lengthen about") != NULL && shown(&ui, "0.3 in/leg") != NULL, "the real duck as a dipole: 0.3 in");
  sweep_all(&ui, 1, 0);
  CHECK(shown(&ui, "Check the") != NULL && shown(&ui, "antenna") != NULL, "nothing attached: no made-up advice");
  CHECK(shown(&ui, "Shorten about") == NULL && shown(&ui, "Lengthen about") == NULL, "none");
}

// ADS-B's band is the one frequency 1090 MHz: no width to span, so its graph is the whole sweep, 1057.3 to
// 1122.7 MHz, and the cursor goes anywhere in it. (Dividing by the band's width crashed CI's simulator.)
static void a_one_frequency_band_graphs_its_sweep(void) {
  ui_state_t ui = charting("ADS-B");
  sweep_dip(&ui, 30);
  CHECK(shown(&ui, "1057.3") != NULL && shown(&ui, "1122.7") != NULL, "the sweep's ends under the corners");
  const unsigned m = preset_index("ADS-B");
  CHECK(chart_band_x(m, 1057300000) == CHART_LEFT && chart_band_x(m, 1122700000) == CHART_RIGHT, "the sweep across");
  for (int i = 0; i < 100; i++) controls_event(&ui, jog(UI_LEFT));
  CHECK(ui.tune.cursor == 0, "the cursor reaches the sweep's first point: %u", ui.tune.cursor);
  CHECK(shown(&ui, "Shorten about") != NULL, "a dip below 1090 MHz: shorten");
}

// The widest: a value like "8.00" (123 px in the big font) beside the longest trim line, on screen.
static void the_widest_advice_fits(void) {
  const char *names[] = {"40m", "160m"};
  for (int n = 0; n < 2; n++) {
    ui_state_t ui = charting(names[n]);
    static float g[101][2];
    for (int i = 0; i < 101; i++) {
      const float s = 8.0f + 0.1f * (float)abs(i - 3);
      g[i][0] = (s - 1.0f) / (s + 1.0f);
      g[i][1] = 0;
    }
    controls_sweep(&ui, (const float (*)[2])g, 101);
    for (int t = 0; t < ANTENNA_TYPES; t++) {
      sim_clear();
      controls_draw(&ui);
      char why[160];
      CHECK(sim_check(why, sizeof why), "%s, type %d: %s", names[n], t, why);
      ui.antenna[ui.selected] = (uint8_t)((t + 1) % ANTENNA_TYPES);
    }
  }
}

// The type is per preset, kept while the NanoVNA is on (no flash writes); Dipole until picked.
static void the_type_is_per_preset(void) {
  CHECK(PRESET_COUNT <= ANTENNA_PRESETS, "room for every preset's type: %u presets", (unsigned)PRESET_COUNT);
  ui_state_t ui = charting("40m");
  sweep_dip(&ui, 10);
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));  // 40m: Vertical
  CHECK(shown(&ui, "Vertical") != NULL, "40m: Vertical");
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_PRESS));  // Back
  controls_event(&ui, jog(UI_PRESS));  // the list
  controls_event(&ui, jog(UI_RIGHT));  // the next preset
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));  // its Chart
  CHECK(ui.screen == SCREEN_CHART && shown(&ui, "Dipole") != NULL, "another preset: still Dipole");
  ui.selected = preset_index("40m");
  CHECK(shown(&ui, "Vertical") != NULL, "40m kept Vertical");
  const sim_text_t *type = shown(&ui, "Vertical");
  if (type) controls_event(&ui, tap(type));
  CHECK(shown(&ui, "EFHW") != NULL, "a tap cycles too");
}

// Where each band's type starts (user 2026-12-19): Dipole for the ham bands 160m to 6m (a wire at home);
// Other for the rest, where the antenna is an HT's, a whip or a module's (2m up, LoRa, CB, airband, FM and
// ADS-B receive). Listed here by name, not by the rule the code uses, so a new preset has to be decided.
static void the_type_starts_by_band(void) {
  static const char *const dipoles[] = {"160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m"};
  ui_state_t ui;
  controls_init(&ui, NULL);
  unsigned n_dipole = 0;
  for (unsigned p = 0; p < PRESET_COUNT; p++) {
    bool dipole = false;
    for (unsigned d = 0; d < sizeof dipoles / sizeof dipoles[0]; d++) dipole |= strcmp(presets[p].name, dipoles[d]) == 0;
    n_dipole += dipole;
    CHECK(ui.antenna[p] == (dipole ? ANTENNA_DIPOLE : ANTENNA_OTHER), "%s starts on %s (%u)", presets[p].name,
          dipole ? "Dipole" : "Other", ui.antenna[p]);
  }
  CHECK(n_dipole == sizeof dipoles / sizeof dipoles[0], "every listed band is a preset");
  ui = charting("LoRa 915");
  CHECK(shown(&ui, "Other") != NULL && shown(&ui, "Dipole") == NULL, "LoRa 915's Chart: the button says Other");
  const sim_text_t *type = shown(&ui, "Other");
  if (type) controls_event(&ui, tap(type));
  CHECK(shown(&ui, "Dipole") != NULL, "a tap still cycles on, round to Dipole");
}

static unsigned square_pixels(void) {  // the cursor's square, inside the chart's area
  unsigned n = 0;
  for (int y = CHART_TOP - 2; y <= CHART_BOTTOM + 2; y++)
    for (int x = CHART_LEFT - 2; x <= CHART_RIGHT + 2; x++) n += sim_pixel(x, y) == COLOR_NOTICE;
  return n;
}

// The cursor: a square on the trace the jog moves a point at a time, within the band (the graph is the
// band), and under the graph its frequency and SWR.
static void the_cursor(void) {
  ui_state_t ui = charting("40m");
  sweep_dip(&ui, 50);
  CHECK(shown(&ui, "Cursor 7.15 MHz: SWR 1.10") != NULL, "starts mid-band");
  CHECK(square_pixels() == 25, "a 5 x 5 square: %u", square_pixels());
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(shown(&ui, "Cursor 7.157 MHz: SWR 1.20") != NULL, "a point at a time, to the kHz");
  for (int i = 0; i < 100; i++) controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "Cursor 7.004 MHz: SWR 3.10") != NULL, "stops at the band's first point (30, 7.0042 MHz)");
  for (int i = 0; i < 100; i++) controls_event(&ui, jog(UI_RIGHT));
  CHECK(shown(&ui, "Cursor 7.296 MHz: SWR 3.10") != NULL, "and its last (70, 7.2958 MHz)");
  CHECK(square_pixels() > 0, "the square at the band's edge");
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));  // Smith
  CHECK(shown(&ui, "Cursor 7.296 MHz: SWR 3.10") != NULL && square_pixels() > 0, "Smith: the same cursor");
  sweep_all(&ui, 1, 0);
  CHECK(shown(&ui, "Cursor 7.296 MHz: SWR >10") != NULL, "nothing attached");
}

// The jog moves the cursor until a press moves the focus to the buttons (Back, the switch), where left and
// right pick and press acts. Switching charts gives the jog back to the cursor.
static void switching_and_leaving_with_the_jog_or_touch(void) {
  ui_state_t ui = charting("40m");
  sweep_all(&ui, 0, 0);
  controls_event(&ui, jog(UI_PRESS));  // cursor -> buttons: Back
  CHECK(ui.focus == CHART_FOCUS_BACK, "Back focused");
  unsigned cursor = ui.tune.cursor;
  controls_event(&ui, jog(UI_RIGHT));  // Back -> Smith
  CHECK(ui.tune.cursor == cursor, "on the buttons, the jog picks a button, not a point");
  controls_event(&ui, jog(UI_RIGHT));  // Smith -> the type
  controls_event(&ui, jog(UI_RIGHT));  // the type -> Field (2026-12-19)
  controls_event(&ui, jog(UI_RIGHT));  // past the last button: stays
  CHECK(ui.focus == CHART_FOCUS_FIELD, "Field is the last button");
  controls_event(&ui, jog(UI_LEFT));   // back to the type
  // Back to the cursor: left past Back (found on the NanoVNA: after picking a type there was no way back).
  controls_event(&ui, jog(UI_PRESS));  // cycle the type: stays on it
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));   // past Back: the cursor
  CHECK(ui.focus == CHART_FOCUS_CURSOR, "left past Back: the cursor again");
  controls_event(&ui, jog(UI_LEFT));
  CHECK(ui.tune.cursor == cursor - 1, "and the jog moves it");
  cursor = ui.tune.cursor;
  controls_event(&ui, jog(UI_PRESS));  // the buttons again: Back
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(shown(&ui, "SWR") != NULL && shown(&ui, "Smith") == NULL, "Smith: the button switches back");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.tune.cursor == cursor + 1, "after switching, the jog moves the cursor again");
  const sim_text_t *swr = shown(&ui, "SWR");
  if (swr) controls_event(&ui, tap(swr));
  CHECK(shown(&ui, "Smith") != NULL, "a tap switches back");
  controls_event(&ui, jog(UI_PRESS));  // cursor -> Back
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_PRESET_DETAIL, "Back with the jog");
  ui = charting("40m");
  const sim_text_t *back = shown(&ui, "Back");
  if (back) controls_event(&ui, tap(back));
  CHECK(ui.screen == SCREEN_PRESET_DETAIL, "Back with a tap");
}

static unsigned white_in_rows(int top, int bottom) {
  unsigned n = 0;
  for (int y = top; y <= bottom; y++)
    for (int x = CHART_LEFT; x <= CHART_RIGHT; x++) n += sim_pixel(x, y) == COLOR_WHITE;
  return n;
}

static void the_trace_is_drawn_where_it_belongs(void) {
  ui_state_t ui = charting("40m");
  sweep_all(&ui, 0, 0);  // SWR 1 everywhere: along the bottom
  sim_clear();
  controls_draw(&ui);
  CHECK(white_in_rows(CHART_BOTTOM, CHART_BOTTOM) > (unsigned)(CHART_RIGHT - CHART_LEFT) * 9 / 10, "SWR 1: the bottom row");
  CHECK(white_in_rows(CHART_BOTTOM - 1, CHART_BOTTOM - 1) > (unsigned)(CHART_RIGHT - CHART_LEFT) * 9 / 10, "2 px thick");
  CHECK(white_in_rows(CHART_TOP, CHART_BOTTOM - 3) == 0, "and nothing above it");
  // The zones behind the trace (scale 3 here): good below 1.5, OK to 3.
  const int x = CHART_LEFT + 3;
  CHECK(sim_pixel(x, chart_swr_y(1.2f, 3)) == COLOR_ZONE_GOOD, "SWR 1.2: the good zone");
  CHECK(sim_pixel(x, chart_swr_y(2.6f, 3)) == COLOR_ZONE_OK, "SWR 2.6: the OK zone (off the 2.5 grid line)");
  sweep_all(&ui, NAN, NAN);
  sim_clear();
  controls_draw(&ui);
  CHECK(white_in_rows(CHART_TOP, CHART_BOTTOM) == 0, "no reading: no trace");
  sweep_all(&ui, 1, 0);
  sim_clear();
  controls_draw(&ui);
  CHECK(white_in_rows(CHART_TOP, CHART_TOP) > (unsigned)(CHART_RIGHT - CHART_LEFT) * 9 / 10, "off the scale: along the top");
  CHECK(ui.tune.top == 10 && sim_pixel(x, chart_swr_y(7.5f, 10)) == COLOR_ZONE_POOR, "nothing attached: the 10 scale, SWR 7.5 poor (between lines)");
}

// The graph is the band: the sweep's margins aren't drawn, and the trace runs right to its sides.
static void the_graph_spans_the_band(void) {
  ui_state_t ui = charting("40m");
  float g[101][2];
  for (int i = 0; i < 101; i++) {  // 40m's band is points 30-70: SWR 1 there, 2 in the margins
    const float swr = i >= 30 && i <= 70 ? 1.0f : 2.0f;
    g[i][0] = (swr - 1) / (swr + 1);
    g[i][1] = 0;
  }
  controls_sweep(&ui, (const float (*)[2])g, 101);
  sim_clear();
  controls_draw(&ui);
  // At each side the trace is where the line from the last margin point (SWR 2) to the first in the band
  // (SWR 1) crosses the edge: between the two.
  unsigned left = 0, right = 0;
  for (int y = chart_swr_y(2.0f, ui.tune.top) - 1; y <= CHART_BOTTOM; y++) {
    left += sim_pixel(CHART_LEFT, y) == COLOR_WHITE;
    right += sim_pixel(CHART_RIGHT, y) == COLOR_WHITE;
  }
  CHECK(left > 0 && right > 0, "the trace reaches both sides: %u, %u", left, right);
  const int y2 = chart_swr_y(2.0f, ui.tune.top);
  unsigned margin = 0;
  for (int x = CHART_LEFT + 6; x <= CHART_RIGHT - 6; x++) margin += sim_pixel(x, y2) == COLOR_WHITE;
  CHECK(margin == 0, "the margins (SWR 2) aren't drawn: %u pixels", margin);
  const sim_text_t *lo = shown(&ui, "7"), *hi = shown(&ui, "7.3");
  CHECK(lo && lo->x <= CHART_LEFT + 2 && hi && hi->x + hi->w >= CHART_RIGHT - 2, "edges labeled at the corners");
}

// Found 2026-12-15: beside a wide value ("4.00"), the advice ran off the screen's right edge.
static void the_advice_fits_beside_a_high_swr(void) {
  static const int dips[] = {0, 10, 50, 90, 100};
  for (unsigned i = 0; i < sizeof dips / sizeof *dips; i++) {
    ui_state_t ui = charting("40m");
    static float g[101][2];
    for (int k = 0; k < 101; k++) {
      const float s = 8.88f + 0.01f * (float)abs(k - dips[i]);  // a wide value: "8.88"
      g[k][0] = (s - 1.0f) / (s + 1.0f);
      g[k][1] = 0;
    }
    controls_sweep(&ui, (const float (*)[2])g, 101);
    sim_clear();
    controls_draw(&ui);
    char why[160] = "";
    CHECK(sim_check(why, sizeof why), "dip at %d, SWR 8.88: the advice fits (%s)", dips[i], why);
  }
}

// UI review 2026-12-15: the scale labeled at every step that fits, a grid line at each.
static void the_scale_is_labeled_at_every_step(void) {
  static const struct { float swr; unsigned top; const char *want; } c[] = {
    {2.5f, 3, "1.5 2 2.5 3"}, {4.0f, 5, "2 3 4 5"}, {8.0f, 10, "2 4 6 8 10"}, {20.0f, 10, "2 4 6 8 10"}};  // over 10: the 10 scale
  for (unsigned i = 0; i < sizeof c / sizeof *c; i++) {
    ui_state_t ui = charting("40m");
    sweep_all(&ui, (c[i].swr - 1.0f) / (c[i].swr + 1.0f), 0);
    sim_clear();
    controls_draw(&ui);
    char got[48] = "";
    for (int y = SCREEN_H; y >= 0; y--)  // bottom up, so the scale reads low to high
      for (unsigned t = 0; t < sim_text_count(); t++) {
        const sim_text_t *s = &sim_texts()[t];
        if (s->y != y || s->x + s->w > CHART_LEFT || s->y < CHART_TOP - 10 || s->y > CHART_BOTTOM) continue;
        if (got[0]) strncat(got, " ", sizeof got - strlen(got) - 1);
        strncat(got, s->text, sizeof got - strlen(got) - 1);
      }
    char why[160] = "";
    const bool fits = sim_check(why, sizeof why);
    CHECK(ui.tune.top == c[i].top && strcmp(got, c[i].want) == 0 && fits,
          "scale %u: \"%s\", want \"%s\" (%s)", ui.tune.top, got, c[i].want, why);
  }
}

// User 2026-12-15 "more granular under 10": unlabeled lines between the labels, a whole step apart on the
// 10 scale and half a step on the 5 (labels at every whole step don't fit: 21 px tall, 13.6 px apart).
static void the_scale_has_lines_between_its_labels(void) {
  static const struct { float swr; unsigned top; float lines[4]; } c[] = {
    {8.0f, 10, {3, 5, 7, 9}}, {4.0f, 5, {1.5f, 2.5f, 3.5f, 4.5f}}};
  for (unsigned i = 0; i < sizeof c / sizeof *c; i++) {
    ui_state_t ui = charting("40m");
    sweep_all(&ui, (c[i].swr - 1.0f) / (c[i].swr + 1.0f), 0);
    sim_clear();
    controls_draw(&ui);
    for (int j = 0; j < 4; j++) {
      const int y = chart_swr_y(c[i].lines[j], c[i].top);
      unsigned lit = 0;  // the line across the graph (the trace crosses at one place at most)
      for (int x = CHART_LEFT + 1; x < CHART_RIGHT; x++) lit += sim_pixel(x, y) == COLOR_GRID;
      CHECK(ui.tune.top == c[i].top && lit > (unsigned)(CHART_RIGHT - CHART_LEFT) * 3 / 4,
            "scale %u: a line at %g (%u px)", c[i].top, (double)c[i].lines[j], lit);
    }
  }
}

static void a_restricted_band_gets_one_line(void) {
  ui_state_t ui = charting("Airband");
  CHECK(shown(&ui, "Restricted band") != NULL, "Airband: the notice");
  ui = charting("NOAA weather");
  CHECK(shown(&ui, "Restricted band") != NULL && shown(&ui, "NOAA weather") != NULL, "beside the longest name");
  ui = charting("40m");
  CHECK(shown(&ui, "Restricted band") == NULL, "40m: none");
}

static color_t pixels[SCREEN_H][SCREEN_W];
static void keep_pixels(void) { for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) pixels[y][x] = sim_pixel(x, y); }
static unsigned pixels_changed(void) {
  unsigned n = 0;
  for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) n += pixels[y][x] != sim_pixel(x, y);
  return n;
}

// A V around point `dip`, with some reactance, so both charts have a shape.
static void sweep_v(ui_state_t *ui, int dip) {
  static float g[101][2];
  for (int i = 0; i < 101; i++) {
    const float s = 1.1f + 0.1f * (float)abs(i - dip);
    g[i][0] = (s - 1.0f) / (s + 1.0f);
    g[i][1] = 0.003f * (float)(i - 50);
  }
  controls_sweep(ui, (const float (*)[2])g, 101);
}

// 2:1 bandwidth (2:1 criteria 2-4). 40m sweeps 6785500-7514500 Hz, 7290 Hz a point; sweep_dip(50) reads 2.0
// or less 9 points each side of 7.15 MHz: 18 x 7290 = 131 kHz, inside the band (7.0-7.3).
static const sim_text_t *starting_2_to_1(const ui_state_t *ui) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strncmp(sim_texts()[i].text, "2:1 ", 4) == 0) return &sim_texts()[i];
  return NULL;
}
#define BAR_Y (CHART_BOTTOM + 2)
static const sim_text_t *drawn(const char *text) {  // in what's on the simulator's screen now
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0) return &sim_texts()[i];
  return NULL;
}

static void the_2_to_1_bandwidth(void) {
  char why[160];
  ui_state_t ui = charting("40m");
  sweep_dip(&ui, 50);
  const sim_text_t *s = starting_2_to_1(&ui);
  CHECK(s && strcmp(s->text, "2:1 131 kHz") == 0, "40m: \"2:1 131 kHz\" (got %s)", s ? s->text : "nothing");
  const sim_text_t *lo = drawn("7"), *hi = drawn("7.3");
  CHECK(s && lo && hi && s->y == lo->y && s->x > lo->x + gfx_text_width("7", &font_body) &&
        s->x + gfx_text_width(s->text, &font_body) < hi->x, "between the edge labels");
  CHECK(sim_check(why, sizeof why), "it fits (%s)", why);
  const int mid = chart_band_x(ui.selected, 7150000), edge = chart_band_x(ui.selected, 7084000);
  CHECK(sim_pixel(mid, BAR_Y) == COLOR_GOOD && sim_pixel(mid, BAR_Y + 1) == COLOR_GOOD, "the bar under 7.15 MHz");
  CHECK(sim_pixel(edge - 3, BAR_Y) == COLOR_BLACK && sim_pixel(CHART_LEFT + 1, BAR_Y) == COLOR_BLACK,
        "nothing under the graph outside the span");
  sweep_all(&ui, 0.1f, 0.0f);  // SWR 1.22 everywhere
  s = starting_2_to_1(&ui);
  CHECK(s && strcmp(s->text, "2:1 whole band") == 0, "under 2 across the band: whole band (got %s)", s ? s->text : "nothing");
  CHECK(sim_pixel(CHART_LEFT, BAR_Y) == COLOR_GOOD && sim_pixel(CHART_RIGHT, BAR_Y) == COLOR_GOOD, "the bar edge to edge");
  sweep_all(&ui, 0.5f, 0.0f);  // SWR 3
  CHECK(!starting_2_to_1(&ui) && sim_pixel_count_in(CHART_LEFT, BAR_Y, CHART_RIGHT - CHART_LEFT + 1, 2, COLOR_GOOD) == 0,
        "over 2 everywhere: no words, no bar");
  sweep_dip(&ui, 50);
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));  // the Smith chart
  CHECK(ui.smith && !starting_2_to_1(&ui) && sim_pixel(mid, BAR_Y) != COLOR_GOOD, "the Smith chart: neither");
  // A Home chart: the same words; a long range's labels leave no room for them, but the bar stays.
  ui_state_t home;
  controls_init(&home, &ops);
  home.screen = SCREEN_SWEEP;
  home.sweep = (sweep_t){.start = 7000000, .stop = 7300000, .step = 1};
  sweep_dip(&home, 50);  // 3000 Hz a point: 18 x 3000 = 54 kHz
  s = starting_2_to_1(&home);
  CHECK(s && strcmp(s->text, "2:1 54 kHz") == 0, "Home chart: \"2:1 54 kHz\" (got %s)", s ? s->text : "nothing");
  home.sweep = (sweep_t){.start = 1240001000, .stop = 1300001000, .step = 1};
  sweep_dip(&home, 50);
  CHECK(!starting_2_to_1(&home) && sim_check(why, sizeof why), "long labels: no words (%s)", why);
  CHECK(sim_pixel((CHART_LEFT + CHART_RIGHT) / 2, BAR_Y) == COLOR_GOOD, "but the bar (mid-range, under the dip)");
}

// SWR 1.0 at point `at`, 1.5 elsewhere: the cursor's square there reaches below the graph, onto the 2:1 bar.
static void sweep_flat_at(ui_state_t *ui, unsigned at) {
  static float g[101][2];
  for (unsigned i = 0; i < 101; i++) { g[i][0] = i == at ? 0.0f : 0.2f; g[i][1] = 0; }
  controls_sweep(ui, (const float (*)[2])g, 101);
}

// Each sweep erases the old trace and draws the new one: no clearing the screen, and the result is exactly
// a full redraw.
static void updates_end_up_as_a_full_redraw(void) {
  for (int smith = 0; smith < 2; smith++) {
    static chart_view_t before, now;
    ui_state_t ui = charting("40m");
    if (smith) { controls_event(&ui, jog(UI_PRESS)); controls_event(&ui, jog(UI_RIGHT)); controls_event(&ui, jog(UI_PRESS)); }
    sweep_v(&ui, 50);
    sim_clear();
    chart_view(&ui, &before);
    draw_chart_view(NULL, &before);
    keep_pixels();
    unsigned texts = sim_text_count();
    sim_clear_texts();
    draw_chart_view(&before, &before);
    CHECK(pixels_changed() == 0, "%s: the same sweep again changes nothing", smith ? "Smith" : "SWR");
    CHECK(sim_text_count() == 0 && texts > 0, "%s: and draws no text", smith ? "Smith" : "SWR");
    for (int step = 0; step < 8; step++) {
      if (step == 0) sweep_v(&ui, 20);
      if (step == 1) controls_event(&ui, jog(UI_RIGHT));  // the cursor moves
      if (step == 2) sweep_all(&ui, NAN, NAN);
      if (step == 3) sweep_all(&ui, 1, 0);
      if (step == 4) sweep_v(&ui, 90);
      if (step == 5) sweep_flat_at(&ui, ui.tune.cursor);  // SWR 1.0 under the cursor: its square on the bar
      if (step == 6) controls_event(&ui, jog(UI_RIGHT));  // and off it again
      if (step == 7) controls_event(&ui, jog(UI_PRESS));  // the focus moves to Back
      chart_view(&ui, &now);
      draw_chart_view(&before, &now);
      keep_pixels();
      sim_clear();
      draw_chart_view(NULL, &now);
      CHECK(pixels_changed() == 0, "%s step %d: the update matches a full redraw (%u pixels differ)",
            smith ? "Smith" : "SWR", step, pixels_changed());
      before = now;
    }
  }
}

// What the NanoVNA calls: the same, keeping only what's shown.
static void the_update_call_matches_a_full_redraw(void) {
  static chart_view_t on_lcd;
  ui_state_t ui = charting("2m");
  sweep_v(&ui, 50);
  sim_clear();
  draw_chart_update(&ui, &on_lcd, false);
  sweep_v(&ui, 30);
  controls_event(&ui, jog(UI_RIGHT));
  draw_chart_update(&ui, &on_lcd, true);
  keep_pixels();
  sim_clear();
  draw_chart(&ui);
  CHECK(pixels_changed() == 0, "draw_chart_update ends as draw_chart (%u pixels differ)", pixels_changed());
}

// Touch moves the cursor too (user 2026-12-19: everything by touch as well as the jog): a tap on the SWR graph
// puts it on the swept point nearest that spot, and gives the jog back to the cursor.
static void a_tap_on_the_graph_moves_the_cursor(void) {
  ui_state_t ui = charting("40m");
  sweep_all(&ui, 0.2f / 2.2f, 0);
  const unsigned p40 = preset_index("40m");
  const int mid_y = (CHART_TOP + CHART_BOTTOM) / 2;
  controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = chart_band_x(p40, 7074000), .y = mid_y});
  CHECK(ui.screen == SCREEN_CHART, "still the Chart");
  CHECK(ui.tune.cursor == tune_nearest(6785500, 7514500, 101, 7074000), "the cursor on 7.074 MHz's point (FT8), got %u",
        ui.tune.cursor);
  CHECK(shown(&ui, "Cursor 7.077 MHz: SWR 1.20") != NULL, "and the line under the graph says so");
  controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = CHART_LEFT - 6, .y = CHART_BOTTOM + 4});
  CHECK(ui.tune.cursor == tune_nearest(6785500, 7514500, 101, 7000000), "a little left of the graph: the band's bottom");
  controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = CHART_RIGHT + 2, .y = CHART_TOP});
  CHECK(ui.tune.cursor == tune_nearest(6785500, 7514500, 101, 7300000), "at its right edge: the band's top");
  controls_event(&ui, jog(UI_PRESS));  // the buttons
  controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = chart_band_x(p40, 7150000), .y = mid_y});
  CHECK(ui.focus == CHART_FOCUS_CURSOR, "a tap on the graph gives the jog back to the cursor");
  controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = SCREEN_W / 2, .y = 10});
  CHECK(ui.tune.cursor == tune_nearest(6785500, 7514500, 101, 7150000), "a tap above the graph moves nothing");
  ui.smith = true;
  const unsigned before = ui.tune.cursor;
  controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = SMITH_X + 30, .y = SMITH_Y});
  CHECK(ui.tune.cursor == before, "on the Smith chart a spot isn't a frequency: nothing moves");
}

int main(void) {
  the_mapping();
  the_scale_fits_the_band();
  the_scale_comes_down_with_a_real_duck();
  the_scale_is_labeled_at_every_step();
  the_scale_has_lines_between_its_labels();
  the_advice_fits_beside_a_high_swr();
  chart_opens_from_a_preset_and_sweeps_its_range();
  one_chart_button_on_the_band();
  a_broken_sweep_keeps_the_last_good_one();
  the_band_buttons_by_touch();
  the_headline();
  the_trim_advice();
  the_type_is_per_preset();
  the_type_starts_by_band();
  the_widest_advice_fits();
  a_one_frequency_band_graphs_its_sweep();
  the_cursor();
  switching_and_leaving_with_the_jog_or_touch();
  a_tap_on_the_graph_moves_the_cursor();
  the_trace_is_drawn_where_it_belongs();
  a_restricted_band_gets_one_line();
  the_graph_spans_the_band();
  the_2_to_1_bandwidth();
  updates_end_up_as_a_full_redraw();
  the_update_call_matches_a_full_redraw();
  if (failures) { printf("FAILED\n"); return 1; }
  printf("ok: chart tests\n");
  return 0;
}
