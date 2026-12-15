/*
 * The choke and through-loss tests (Radio repo, matchet/docs/plans/handheld-ui.md, Choke and through loss
 * criteria 1-9):
 *   make -C matchet port2-test
 * Expected R, ratings, losses and statuses are the app's balun.py on the same synthetic S21 sweeps
 * (2026-12-15): 101 points 1.8-54 MHz; the impedance or loss on straight lines between the points below.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/gfx.h"
#include "../ui/port2.h"
#include "../ui/screens.h"
#include "../ui/transformer.h"
#include "../ui/ui.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

#define N 101
static float s21[N][2];

static double mhz(unsigned i) { return (TRANSFORMER_START + (double)(TRANSFORMER_STOP - TRANSFORMER_START) * i / (N - 1)) / 1e6; }

// Straight lines between rows of (MHz, a, b), as the generator's lines().
static void between(const double (*pts)[3], unsigned rows, double f, double *a, double *b) {
  for (unsigned k = 0; k + 1 < rows; k++)
    if (f <= pts[k + 1][0]) {
      const double t = (f - pts[k][0]) / (pts[k + 1][0] - pts[k][0]);
      *a = pts[k][1] + (pts[k + 1][1] - pts[k][1]) * t;
      *b = pts[k][2] + (pts[k + 1][2] - pts[k][2]) * t;
      return;
    }
}

// A choke of R + jX in series: S21 = 100 / (100 + Z).
static const double choke_pts[][3] = {{1.8, 5, 0}, {3.9, 300, 100}, {7.1, 700, 400}, {10.1, 1500, -800},
                                      {14.2, 6000, 2000}, {18.1, 20000, 5000}, {21.2, 900, 3000}, {24.9, 400, 100},
                                      {28.9, 2000, 0}, {52.0, 5000, 0}, {54.0, 5000, 0}};
static void choke_sweep(void) {
  for (unsigned i = 0; i < N; i++) {
    double r, x;
    between(choke_pts, sizeof choke_pts / sizeof choke_pts[0], mhz(i), &r, &x);
    const double re = 100 + r, d = re * re + x * x;  // 100 / (re + jx) = 100 (re - jx) / d
    s21[i][0] = (float)(100 * re / d);
    s21[i][1] = (float)(-100 * x / d);
  }
}

// A loss in dB (the second column; the third unused), phase -i/50 turns.
static const double loss_pts[][3] = {{1.8, -0.3, 0}, {3.8, -0.05, 0}, {7.0, 0.5, 0}, {30.0, 3.0, 0}, {50.0, 45.0, 0}, {54.0, 45.0, 0}};
static void loss_sweep(void) {
  for (unsigned i = 0; i < N; i++) {
    double db, unused;
    between(loss_pts, sizeof loss_pts / sizeof loss_pts[0], mhz(i), &db, &unused);
    const double size = pow(10, -db / 20), turn = -2 * 3.14159265358979 * i / 50;  // no M_PI: strict C11 (glibc) leaves it out
    s21[i][0] = (float)(size * cos(turn));
    s21[i][1] = (float)(size * sin(turn));
  }
}

static void flat_sweep(float size) {
  for (unsigned i = 0; i < N; i++) { s21[i][0] = size; s21[i][1] = 0; }
}

// --- the choke: the app's analyze_choke ----------------------------------------------------------------
static void test_choke_matches_the_app(void) {
  static const double r[TRANSFORMER_BANDS] = {5.000, 298.314, 690.000, 1557.073, 6459.487, 19576.410, 1429.871, 417.838, 2005.714, 4988.571};
  static const uint8_t rating[TRANSFORMER_BANDS] = {CHOKE_BENEATH, CHOKE_WEAK, CHOKE_FAIR, CHOKE_GOOD, CHOKE_PLENTY,
                                                     CHOKE_BEYOND, CHOKE_GOOD, CHOKE_WEAK, CHOKE_GOOD, CHOKE_GOOD};
  int16_t got_r[TRANSFORMER_BANDS];
  uint8_t got[TRANSFORMER_BANDS];
  choke_sweep();
  CHECK(choke_read((const float (*)[2])s21, N, got_r, got), "something arrives");
  for (unsigned b = 0; b < TRANSFORMER_BANDS; b++) {
    CHECK(got[b] == rating[b], "%s: rating %u, the app's %u", transformer_band(b), got[b], rating[b]);
    if (rating[b] == CHOKE_BEYOND || rating[b] == CHOKE_BENEATH) continue;  // R isn't shown for these
    const double tolerance = fmax(1.0, r[b] * 0.001);
    CHECK(fabs(got_r[b] - r[b]) <= tolerance, "%s: R %d, the app's %.3f", transformer_band(b), got_r[b], r[b]);
  }
}

// The rating's edges, exactly as the app's choke_rating (loss in dB first, then |Z|, then R).
static void test_choke_rating_edges(void) {
  CHECK(choke_rating(100, 100, 40.01f) == CHOKE_BEYOND, "over 40 dB: beyond");
  CHECK(choke_rating(100, 100, 40.0f) == CHOKE_WEAK, "40 dB itself is measured");
  CHECK(choke_rating(10, 10, 0.99f) == CHOKE_BENEATH, "under 1 dB: beneath");
  CHECK(choke_rating(10, 10, 1.0f) == CHOKE_WEAK, "1 dB itself is measured");
  CHECK(choke_rating(499, 499.9f, 10) == CHOKE_WEAK, "|Z| under 500: weak");
  CHECK(choke_rating(400, 500, 10) == CHOKE_FAIR, "|Z| 500 with R under 1000: fair");
  CHECK(choke_rating(-600, 700, 10) == CHOKE_FAIR, "a negative R (noise) is fair, not good");
  CHECK(choke_rating(999.9f, 2000, 10) == CHOKE_FAIR, "R just under 1000: fair");
  CHECK(choke_rating(1000, 2000, 10) == CHOKE_GOOD, "R 1000: good");
  CHECK(choke_rating(4999.9f, 6000, 30) == CHOKE_GOOD, "R just under 5000: good");
  CHECK(choke_rating(5000, 6000, 30) == CHOKE_PLENTY, "R 5000: plenty");
}

// --- through loss: the app's analyze_loss ----------------------------------------------------------------
static void test_loss_matches_the_app(void) {
  static const double direct[TRANSFORMER_BANDS] = {-0.3000, -0.0349, 0.5022, 0.8426, 1.2965, 1.6937, 2.0341, 2.4313, 2.8852, 45.0};
  static const uint8_t status[TRANSFORMER_BANDS] = {LOSS_GAIN, LOSS_LOSS, LOSS_LOSS, LOSS_LOSS, LOSS_LOSS,
                                                     LOSS_LOSS, LOSS_LOSS, LOSS_LOSS, LOSS_LOSS, LOSS_BEYOND};
  int16_t got[TRANSFORMER_BANDS];
  uint8_t got_status[TRANSFORMER_BANDS];
  loss_sweep();
  for (int pair = 0; pair <= 1; pair++) {
    CHECK(loss_read((const float (*)[2])s21, N, pair, got, got_status), "something arrives");
    for (unsigned b = 0; b < TRANSFORMER_BANDS; b++) {
      // Back to back, the status is the pair's (as the app) and the loss each one's half.
      CHECK(got_status[b] == status[b], "%s pair %d: status %u, the app's %u", transformer_band(b), pair, got_status[b], status[b]);
      if (status[b] == LOSS_BEYOND) continue;
      const double want = direct[b] / (pair ? 2 : 1);
      CHECK(fabs(got[b] / 100.0 - want) <= 0.01, "%s pair %d: %.2f dB, the app's %.4f", transformer_band(b), pair, got[b] / 100.0, want);
    }
  }
}

static void test_loss_gain_edge(void) {
  int16_t got[TRANSFORMER_BANDS];
  uint8_t st[TRANSFORMER_BANDS];
  flat_sweep((float)pow(10, 0.099 / 20));  // 0.099 dB of gain: noise, a loss of about 0
  loss_read((const float (*)[2])s21, N, false, got, st);
  CHECK(st[0] == LOSS_LOSS && got[0] == -10, "0.099 dB gain: loss -0.10 (shown as ~0), got %u %d", st[0], got[0]);
  flat_sweep((float)pow(10, 0.101 / 20));
  loss_read((const float (*)[2])s21, N, false, got, st);
  CHECK(st[0] == LOSS_GAIN, "0.101 dB gain: gain, got %u", st[0]);
  flat_sweep(2.0f);  // 6 dB of gain (the app refuses past |S21| 1.05; live, it's that band's "gain?")
  loss_read((const float (*)[2])s21, N, false, got, st);
  CHECK(st[9] == LOSS_GAIN, "6 dB gain: gain, got %u", st[9]);
}

// --- nothing arrives, and bad readings ------------------------------------------------------------------
static void test_nothing_arrives(void) {
  int16_t v[TRANSFORMER_BANDS];
  uint8_t s[TRANSFORMER_BANDS];
  flat_sweep(0.009f);  // 41 dB down everywhere: the app's error
  CHECK(!choke_read((const float (*)[2])s21, N, v, s), "choke: nothing arrives");
  CHECK(!loss_read((const float (*)[2])s21, N, false, v, s), "loss: nothing arrives");
  flat_sweep(0.0f);  // nothing at all: no division by zero
  CHECK(!choke_read((const float (*)[2])s21, N, v, s), "choke: zero everywhere");
  flat_sweep(0.009f);
  s21[50][0] = 0.5f;  // one point arrives: not "nothing"
  CHECK(choke_read((const float (*)[2])s21, N, v, s), "one point arriving is enough");
}

static void test_bad_readings(void) {
  int16_t v[TRANSFORMER_BANDS];
  uint8_t s[TRANSFORMER_BANDS];
  choke_sweep();
  s21[0][0] = NAN;            // 160m's point
  s21[96][1] = INFINITY;      // 6m's (51.912 MHz)
  choke_read((const float (*)[2])s21, N, v, s);
  CHECK(s[0] == CHOKE_NO_READING && s[9] == CHOKE_NO_READING, "bad points: no reading, got %u %u", s[0], s[9]);
  CHECK(s[1] == CHOKE_WEAK, "the others still read");
  loss_sweep();
  s21[0][0] = NAN;
  loss_read((const float (*)[2])s21, N, false, v, s);
  CHECK(s[0] == LOSS_NO_READING && s[1] == LOSS_LOSS, "loss: bad point no reading, got %u %u", s[0], s[1]);
  float none[N][2];
  for (unsigned i = 0; i < N; i++) { none[i][0] = NAN; none[i][1] = 0; }
  CHECK(!choke_read((const float (*)[2])none, N, v, s), "every point bad: nothing arrives");
  CHECK(!choke_read((const float (*)[2])s21, 1, v, s), "under 2 points: no sweep");
}

// --- the screens (criteria 1-6, 8) ---------------------------------------------------------------------
static uint32_t swept_start, swept_stop, thru_start, thru_stop;
static unsigned sweeps_asked, stops;
static bool has_thru;
static void fake_sweep(uint32_t start, uint32_t stop) { swept_start = start; swept_stop = stop; sweeps_asked++; }
static void fake_stop(void) { stops++; }
static bool fake_thru(uint32_t start, uint32_t stop) { thru_start = start; thru_stop = stop; return has_thru; }
static const nanovna_ops_t ops = {.tune = fake_sweep, .stop = fake_stop, .thru = fake_thru};

static ui_event_t jog(ui_event_kind_t kind) { return (ui_event_t){.kind = kind}; }

static const sim_text_t *shown(const ui_state_t *ui, const char *text) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0) return &sim_texts()[i];
  return NULL;
}
static bool shown_in(const ui_state_t *ui, const char *text, color_t c) {
  const sim_text_t *t = shown(ui, text);
  if (!t) return false;
  for (int y = t->y; y < t->y + t->h; y++) for (int x = t->x; x < t->x + t->w; x++) if (sim_pixel(x, y) == c) return true;
  return false;
}

// Home, down twice to Test balun, press; then What tilted `what` steps on.
static ui_state_t setup(unsigned what) {
  ui_state_t ui;
  sweeps_asked = stops = 0;
  thru_start = thru_stop = 0;
  controls_init(&ui, &ops);
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  for (unsigned i = 0; i < what; i++) controls_event(&ui, jog(UI_RIGHT));
  return ui;
}

static void test_home_and_what(void) {
  ui_state_t ui = setup(0);
  CHECK(ui.screen == SCREEN_TRANSFORMER_SETUP, "Home's third button opens the setup");
  controls_event(&ui, jog(UI_LEFT));  // What back round to Transformer, then Back to Home
  controls_event(&ui, jog(UI_RIGHT));
  ui.focus = SETUP_FOCUS_BACK;
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_HOME && shown(&ui, "Test balun") && !shown(&ui, "Test transformer"), "Home: Test balun (criterion 1)");
  ui = setup(0);
  CHECK(shown(&ui, "Transformer") && shown(&ui, "Ratio") && shown(&ui, "Resistor"), "What starts on Transformer, with its rows");
  static const char *const names[] = {"Choke", "Loss direct", "Loss back to back", "Transformer"};
  for (unsigned i = 0; i < 4; i++) {
    controls_event(&ui, jog(UI_RIGHT));
    CHECK(shown(&ui, names[i]) != NULL, "What step %u: %s", i + 1, names[i]);
    CHECK((shown(&ui, "Ratio") != NULL) == (i == 3), "%s: Ratio only for Transformer", names[i]);
  }
  controls_event(&ui, jog(UI_LEFT));
  CHECK(shown(&ui, "Loss back to back") != NULL, "tilting left goes back, wrapping");
}

static void test_setup_wiring_and_thru(void) {
  has_thru = false;
  ui_state_t ui = setup(1);  // Choke
  CHECK(shown(&ui, "PORT 2's center pin;") && shown(&ui, "Antenna off. Short wires:"), "choke wiring in words (criterion 2)");
  CHECK(shown_in(&ui, "No THRU calibration: numbers", COLOR_POOR), "no THRU: the red line (criterion 3)");
  CHECK(thru_start == TRANSFORMER_START && thru_stop == TRANSFORMER_STOP, "THRU asked for 1.8-54 MHz, got %u-%u", thru_start, thru_stop);
  CHECK(sweeps_asked == 0, "nothing sweeps on the setup");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(shown(&ui, "PORT 1, output to PORT 2.") != NULL, "loss direct wiring");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(shown(&ui, "one to PORT 1, one to PORT 2.") != NULL, "back to back wiring");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(!shown(&ui, "No THRU calibration: numbers"), "Transformer (PORT 1 only): no THRU line");
  has_thru = true;
  ui = setup(1);
  CHECK(!shown(&ui, "No THRU calibration: numbers"), "with a THRU: no line");
}

static void test_focus_and_start(void) {
  ui_state_t ui = setup(1);  // Choke: What, then Start
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.focus == SETUP_FOCUS_START, "choke: one press from What to Start, got %u", ui.focus);
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_TRANSFORMER && sweeps_asked == 1 && swept_start == TRANSFORMER_START &&
        swept_stop == TRANSFORMER_STOP, "Start sweeps 1.8-54 MHz");
  CHECK(shown(&ui, "Sweeping") != NULL, "waiting for the first sweep");
  controls_event(&ui, jog(UI_PRESS));  // Back
  CHECK(ui.screen == SCREEN_TRANSFORMER_SETUP && stops == 1, "Back pauses the sweep (criterion 8)");
  ui = setup(0);  // Transformer: What, Ratio, Resistor, Start
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.focus == SETUP_FOCUS_START, "transformer: three presses to Start, got %u", ui.focus);
}

static ui_state_t result(unsigned what, bool thru, void (*sweep)(void)) {
  has_thru = thru;
  ui_state_t ui = setup(what);
  for (unsigned i = 0; i < 4 && ui.screen == SCREEN_TRANSFORMER_SETUP; i++) controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_TRANSFORMER, "what %u: started", what);
  sweep();
  controls_sweep(&ui, (const float (*)[2])s21, N);  // the S11 handler leaves these tests alone
  controls_sweep_s21(&ui, (const float (*)[2])s21, N);
  return ui;
}

static void test_choke_result(void) {
  ui_state_t ui = result(1, true, choke_sweep);
  CHECK(shown(&ui, "Good or better: 6 of 10") != NULL, "summary: good, plenty and beyond count (criterion 4)");
  CHECK(shown(&ui, "under 12") && shown_in(&ui, "none", COLOR_POOR), "160m beneath");
  CHECK(shown(&ui, "R 298") && shown_in(&ui, "weak", COLOR_POOR), "80m weak, red");
  CHECK(shown(&ui, "R 690") && shown_in(&ui, "fair", COLOR_OK), "40m fair, yellow");
  CHECK(shown(&ui, "R 1557") && shown_in(&ui, "good", COLOR_GOOD), "30m good, green");
  CHECK(shown(&ui, "R 6459") && shown_in(&ui, "plenty", COLOR_GOOD), "20m plenty, green");
  CHECK(shown(&ui, "over 10k") != NULL, "17m beyond");
  ui = result(1, false, choke_sweep);
  CHECK(shown_in(&ui, "No THRU cal: may be far off", COLOR_POOR) && !shown(&ui, "Good or better: 6 of 10"),
        "no THRU: the red line in the summary's place (criterion 3)");
  ui = result(1, true, choke_sweep);
  s21[0][0] = NAN;
  controls_sweep_s21(&ui, (const float (*)[2])s21, N);
  CHECK(shown(&ui, "--") != NULL, "a bad point: --");
}

static void test_loss_result(void) {
  ui_state_t ui = result(2, true, loss_sweep);
  CHECK(shown(&ui, "Most 2.89 dB on 10m") != NULL, "summary: the most over clean bands (criterion 5)");
  CHECK(shown_in(&ui, "gain?", COLOR_POOR), "160m: gain past 0.1 dB, red");
  CHECK(shown(&ui, "~0") && shown(&ui, "0.50 dB") && shown(&ui, "over 40"), "80m ~0, 40m 0.50, 6m over 40");
  ui = result(3, true, loss_sweep);
  CHECK(shown(&ui, "Most 1.44 dB each on 10m") && shown(&ui, "0.25 dB") && shown(&ui, "over 20"), "back to back: halves");
  ui = result(2, true, loss_sweep);
  flat_sweep(0.009f);
  controls_sweep_s21(&ui, (const float (*)[2])s21, N);
  CHECK(shown_in(&ui, "Nothing at PORT 2? Check wiring", COLOR_NOTICE), "nothing arrives (criterion 6)");
  ui = result(0, true, choke_sweep);  // the transformer ignores S21
  const int16_t zero[TRANSFORMER_BANDS] = {0};
  controls_sweep_s21(&ui, (const float (*)[2])s21, N);
  CHECK(memcmp(ui.transformer.value, zero, sizeof zero) == 0, "the transformer's result ignores S21");
}

// Criterion 8: each update ends up as a full redraw; the same sweep again draws nothing.
static void updates_end_up_as_a_full_redraw(void) {
  static color_t kept[SCREEN_H][SCREEN_W];
  static void (*const choke_steps[])(void) = {choke_sweep, choke_sweep, loss_sweep, choke_sweep};
  for (unsigned what = 1; what <= 3; what++) {
    for (int thru = 0; thru <= 1; thru++) {
      static transformer_view_t on_lcd;
      ui_state_t ui = result(what, thru, choke_sweep);
      sim_clear();
      draw_transformer_update(&ui, &on_lcd, false);
      for (unsigned step = 0; step < 6; step++) {
        if (step < 4) choke_steps[step]();
        else flat_sweep(step == 4 ? 0.009f : 1.0f);  // nothing arrives; then everything, ~0 or R 0
        if (step == 3) s21[0][0] = NAN;
        controls_sweep_s21(&ui, (const float (*)[2])s21, N);
        sim_clear_texts();
        draw_transformer_update(&ui, &on_lcd, true);
        CHECK(step != 1 || sim_text_count() == 0, "what %u: the same sweep again draws nothing", what);
        for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) kept[y][x] = sim_pixel(x, y);
        sim_clear();
        draw_transformer(&ui);
        int bad = 0;
        for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) bad += kept[y][x] != sim_pixel(x, y);
        CHECK(!bad, "what %u thru %d step %u: %d pixels differ from a full redraw", what, thru, step, bad);
      }
    }
  }
}

int main(void) {
  test_choke_matches_the_app();
  test_choke_rating_edges();
  test_loss_matches_the_app();
  test_loss_gain_edge();
  test_nothing_arrives();
  test_bad_readings();
  test_home_and_what();
  test_setup_wiring_and_thru();
  test_focus_and_start();
  test_choke_result();
  test_loss_result();
  updates_end_up_as_a_full_redraw();
  if (failures) { printf("%d failed\n", failures); return 1; }
  printf("port2: all passed\n");
  return 0;
}
