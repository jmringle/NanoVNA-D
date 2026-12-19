/*
 * Home's SWR chart and Smith chart over any range (Radio repo, matchet/docs/plans/handheld-ui.md, "Home's
 * SWR chart and Smith chart", criteria 1-8):
 *   make -C matchet sweep-test
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../restricted.h"
#include "../sim/sim.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/sweep.h"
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
static const nanovna_ops_t no_sweeps = {0};

static void ev(ui_state_t *ui, ui_event_kind_t kind) { controls_event(ui, (ui_event_t){.kind = kind}); }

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
// Some text drawn that starts with `start`, or NULL.
static const sim_text_t *starting(const ui_state_t *ui, const char *start) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strncmp(sim_texts()[i].text, start, strlen(start)) == 0) return &sim_texts()[i];
  return NULL;
}
static void touch_text(ui_state_t *ui, const char *text) {
  const sim_text_t *t = shown(ui, text);
  CHECK(t != NULL, "'%s' is on the screen to touch", text);
  if (t) controls_event(ui, (ui_event_t){.kind = UI_TOUCH, .x = t->x + t->w / 2, .y = t->y + t->h / 2});
}
static bool fits(const ui_state_t *ui) {
  char why[160];
  sim_clear();
  controls_draw(ui);
  const bool ok = sim_check(why, sizeof why);
  if (!ok) printf("  (%s)\n", why);
  return ok;
}

// Home, right `steps` times, press.
static ui_state_t from_home(unsigned steps) {
  ui_state_t ui;
  swept[0] = 0;
  sweeps_asked = stops = 0;
  controls_init(&ui, &ops);
  for (unsigned i = 0; i < steps; i++) ev(&ui, UI_RIGHT);
  ev(&ui, UI_PRESS);
  return ui;
}
#define HOME_CHART 4

static void the_arithmetic(void) {
  char t[32];
  static const struct { uint32_t hz; const char *text; } hz[] = {
    {600, "600 Hz"}, {999, "999 Hz"}, {1000, "1 kHz"}, {1600, "1.6 kHz"}, {50000, "50 kHz"},
    {999999, "999.999 kHz"}, {1000000, "1 MHz"}, {1050000, "1.05 MHz"}, {7157400, "7.157 MHz"},
    {1999600, "2 MHz"}, {900000000, "900 MHz"}, {2700000000u, "2700 MHz"}};
  for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; i++) {
    format_hz(t, sizeof t, hz[i].hz);
    CHECK(strcmp(t, hz[i].text) == 0, "%u Hz is '%s', not '%s'", (unsigned)hz[i].hz, hz[i].text, t);
  }
  static const struct { float g[2]; const char *text; } z[] = {
    {{0, 0}, "50+j0 ohm"}, {{-1.0f / 3, 0}, "25+j0 ohm"}, {{0.2f, 0.4f}, "50+j50 ohm"},
    {{0.2f, -0.4f}, "50-j50 ohm"}, {{0.9999f, 0}, "over 9999 ohm"}, {{1, 0}, "over 9999 ohm"},
    {{-1, 0}, "0+j0 ohm"}};
  for (unsigned i = 0; i < sizeof z / sizeof z[0]; i++) {
    CHECK(format_impedance(t, sizeof t, z[i].g) && strcmp(t, z[i].text) == 0, "S11 %g%+gj is '%s', not '%s'",
          (double)z[i].g[0], (double)z[i].g[1], z[i].text, t);
  }
  const float bad[2] = {NAN, 0}, inf[2] = {0, INFINITY};
  CHECK(!format_impedance(t, sizeof t, bad) && t[0] == 0, "no reading: no impedance");
  CHECK(!format_impedance(t, sizeof t, inf) && t[0] == 0, "infinite: no impedance");
  CHECK(!format_impedance(t, 4, z[0].g) && t[0] == 0, "too small a buffer: nothing, not half");

  sweep_t s;
  sweep_init(&s);
  CHECK(s.start == 50000 && s.stop == 900000000 && sweep_step_hz(s.step) == 1000000, "first: 50 kHz-900 MHz, 1 MHz steps");
  sweep_turn(&s, SWEEP_START, 1);
  CHECK(s.start == 1000000, "50 kHz up a 1 MHz step: 1 MHz, not 1.05 (%u)", (unsigned)s.start);
  sweep_turn(&s, SWEEP_START, 1);
  CHECK(s.start == 2000000, "then 2 MHz");
  sweep_turn(&s, SWEEP_START, -1); sweep_turn(&s, SWEEP_START, -1); sweep_turn(&s, SWEEP_START, -1);
  CHECK(s.start == SWEEP_MIN_HZ, "down past 0: held at 600 Hz, not wrapped round (%u)", (unsigned)s.start);
  s.step = 0;
  sweep_turn(&s, SWEEP_START, 1);
  CHECK(s.start == 1000, "600 Hz up 1 kHz: 1 kHz");
  s.start = 899500000; s.step = SWEEP_FIRST_STEP;
  sweep_turn(&s, SWEEP_START, 1);
  CHECK(s.start == 900000000 - SWEEP_GAP_HZ, "Start up to Stop: held 1 kHz under it (%u)", (unsigned)s.start);
  sweep_turn(&s, SWEEP_STOP, -1);
  CHECK(s.stop == 900000000, "Stop down to Start: held 1 kHz over it (%u)", (unsigned)s.stop);
  s.stop = 2650000000u; s.step = 5;
  sweep_turn(&s, SWEEP_STOP, 1);
  CHECK(s.stop == SWEEP_MAX_HZ, "Stop up past 2.7 GHz: held there (%u)", (unsigned)s.stop);
  sweep_turn(&s, SWEEP_STOP, 1);
  CHECK(s.stop == SWEEP_MAX_HZ, "and again: still there");
  s.step = 0;
  sweep_turn(&s, SWEEP_STEP, -1);
  CHECK(s.step == SWEEP_STEPS - 1 && sweep_step_hz(s.step) == 100000000, "Step down from 1 kHz: round to 100 MHz");
  sweep_turn(&s, SWEEP_STEP, 1);
  CHECK(s.step == 0 && sweep_step_hz(0) == 1000, "and up again: 1 kHz");
  s = (sweep_t){.start = 3000000000u, .stop = 5, .step = 200};  // nonsense from a stray write: made sane
  sweep_turn(&s, SWEEP_START, 1);
  CHECK(s.start >= SWEEP_MIN_HZ && s.stop <= SWEEP_MAX_HZ && s.start + SWEEP_GAP_HZ <= s.stop && s.step < SWEEP_STEPS,
        "a bad range is put back inside the limits (%u-%u, step %u)", (unsigned)s.start, (unsigned)s.stop, s.step);
  s = (sweep_t){.start = 1000000, .stop = 300000000, .step = 3};
  CHECK(!sweep_harmonics(&s), "up to 300 MHz: no harmonics");
  s.stop = 301000000;
  CHECK(sweep_harmonics(&s), "past 300 MHz: harmonics");
}

static void home(void) {
  ui_state_t ui;
  controls_init(&ui, &ops);
  for (unsigned i = 0; i < HOME_CHART; i++) ev(&ui, UI_RIGHT);
  CHECK(lit(&ui, "Chart"), "Home's fifth button: Chart");
  ev(&ui, UI_RIGHT);
  CHECK(lit(&ui, "Chart"), "the last: right stays there");
  CHECK(!shown(&ui, "SWR chart") && !shown(&ui, "Smith chart"), "one Chart button (its switch for Smith)");
  CHECK(shown(&ui, "Bands") && shown(&ui, "Cable check") && fits(&ui), "all five on the screen, nothing overlapping");
  controls_init(&ui, &no_sweeps);
  CHECK(!shown(&ui, "Chart"), "no sweeps: no chart on Home");
  controls_init(&ui, &ops);
  touch_text(&ui, "Chart");
  CHECK(ui.screen == SCREEN_SWEEP_SETUP && !ui.smith, "a touch on Chart: its setup, for the SWR graph");
}

static void setup_screen(void) {
  ui_state_t ui = from_home(HOME_CHART);
  CHECK(ui.screen == SCREEN_SWEEP_SETUP && !ui.smith, "Chart: the setup, for the SWR graph");
  CHECK(sweeps_asked == 0, "nothing sweeps on the setup");
  CHECK(shown(&ui, "Chart: any range") && lit(&ui, "Start") && shown(&ui, "50 kHz") && shown(&ui, "900 MHz") &&
        shown(&ui, "1 MHz"), "Start lit; 50 kHz to 900 MHz, 1 MHz steps");
  ev(&ui, UI_RIGHT);
  CHECK(shown(&ui, "1 MHz") && ui.sweep.start == 1000000, "tilt: Start 1 MHz");
  ev(&ui, UI_PRESS);
  CHECK(lit(&ui, "Stop"), "press: on to Stop");
  ev(&ui, UI_LEFT);
  CHECK(ui.sweep.stop == 899000000 && shown(&ui, "899 MHz"), "tilt left: Stop 899 MHz");
  ev(&ui, UI_PRESS);
  CHECK(lit(&ui, "Step"), "press: on to Step");
  ev(&ui, UI_RIGHT);
  CHECK(shown(&ui, "10 MHz") && sweep_step_hz(ui.sweep.step) == 10000000, "tilt: 10 MHz steps");
  ev(&ui, UI_PRESS);
  CHECK(lit(&ui, "Chart"), "press: Chart lit");
  ev(&ui, UI_LEFT);
  CHECK(lit(&ui, "Back"), "left: Back");
  ev(&ui, UI_LEFT);
  CHECK(lit(&ui, "Start"), "left past Back: Start again");
  ev(&ui, UI_RIGHT);
  CHECK(ui.sweep.start == 10000000, "Start up a 10 MHz step: 10 MHz (%u)", (unsigned)ui.sweep.start);
  CHECK(sweeps_asked == 0, "still nothing swept");
  touch_text(&ui, "Stop");
  CHECK(ui.focus == SWEEP_STOP && ui.sweep.stop == 899000000, "a touch on Stop: lit for the jog, no step (- and + step) (%u)",
        (unsigned)ui.sweep.stop);
  CHECK(fits(&ui), "the setup fits");
  touch_text(&ui, "Back");
  CHECK(ui.screen == SCREEN_HOME && lit(&ui, "Chart"), "Back: Home, on Chart");

  ui = from_home(HOME_CHART);
  ev(&ui, UI_LEFT);
  ev(&ui, UI_LEFT);  // tilting left on Start: down
  CHECK(ui.sweep.start == SWEEP_MIN_HZ && shown(&ui, "600 Hz"), "Start down to the limit: 600 Hz");
  ui.focus = SWEEP_STEP + 2;  // Chart: left of it is Back
  touch_text(&ui, "Back");
  CHECK(ui.screen == SCREEN_HOME && lit(&ui, "Chart"), "Back: Home, on Chart");
}

// The n-th text drawn that is exactly `text` (0: the first), or NULL.
static const sim_text_t *nth(const ui_state_t *ui, const char *text, unsigned n) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0 && n-- == 0) return &sim_texts()[i];
  return NULL;
}
static void tap_text(ui_state_t *ui, const sim_text_t *t) {
  if (t) controls_event(ui, (ui_event_t){.kind = UI_TOUCH, .x = t->x + t->w / 2, .y = t->y + t->h / 2});
}

// - and + at each value row's right end (user 2026-12-19: everything by touch as well as the jog): touch steps
// down as well as up, as tilting does.
static void minus_and_plus(void) {
  ui_state_t ui = from_home(HOME_CHART);
  CHECK(nth(&ui, "-", 2) && nth(&ui, "+", 2) && !nth(&ui, "+", 3), "- and + on each of Start, Stop and Step");
  const sim_text_t *plus = nth(&ui, "+", 0), *start = shown(&ui, "Start");
  CHECK(plus && start && plus->y == start->y && plus->x > SCREEN_W - 40, "at the right end of Start's row");
  CHECK(plus && plus->w >= 6, "big enough to see");
  tap_text(&ui, nth(&ui, "+", 0));
  CHECK(ui.sweep.start == 1000000, "+ on Start: up a step, 1 MHz (%u)", (unsigned)ui.sweep.start);
  tap_text(&ui, nth(&ui, "-", 0));
  tap_text(&ui, nth(&ui, "-", 0));
  CHECK(ui.sweep.start == SWEEP_MIN_HZ, "- on Start: down, to the limit (%u)", (unsigned)ui.sweep.start);
  tap_text(&ui, nth(&ui, "-", 1));
  CHECK(ui.sweep.stop == 899000000 && ui.focus == SWEEP_STOP, "- on Stop: down a step, Stop lit (%u)", (unsigned)ui.sweep.stop);
  tap_text(&ui, nth(&ui, "+", 1));
  CHECK(ui.sweep.stop == 900000000, "+ on Stop: back up");
  tap_text(&ui, nth(&ui, "+", 2));
  CHECK(sweep_step_hz(ui.sweep.step) == 10000000, "+ on Step: 10 MHz steps");
  tap_text(&ui, nth(&ui, "-", 2));
  CHECK(sweep_step_hz(ui.sweep.step) == 1000000, "- on Step: back to 1 MHz");
  CHECK(fits(&ui), "the setup with - and + fits");
  ui.focus = SWEEP_START;
  CHECK(fits(&ui), "and with a row lit");
  ui.sweep.start = SWEEP_MAX_HZ - SWEEP_GAP_HZ - 1000;  // the longest values: GHz in MHz, kHz digits
  ui.sweep.stop = SWEEP_MAX_HZ - 1000;                  // ("2699.999 MHz": the simulator found it)
  CHECK(fits(&ui), "the longest values don't run into the -");
}

static void setup_notes(void) {
  ui_state_t ui = from_home(HOME_CHART);
  ui.sweep = (sweep_t){.start = 7000000, .stop = 7300000, .step = 1};
  uint32_t lo, hi;
  CHECK(!restricted_overlap(7000000, 7300000, &lo, &hi), "(7.0-7.3 MHz touches no restricted band)");
  CHECK(!starting(&ui, "Restricted") && !starting(&ui, "Above 300 MHz"), "40 m: no notices");
  CHECK(fits(&ui), "40 m fits");
  ui.sweep = (sweep_t){.start = 50000, .stop = 900000000, .step = 3};
  CHECK(restricted_overlap(50000, 900000000, &lo, &hi), "(the first range touches a restricted band)");
  CHECK(starting(&ui, "Restricted band") && starting(&ui, "47 CFR 15.205"), "a restricted range: the notice");
  CHECK(starting(&ui, "Above 300 MHz"), "past 300 MHz: the harmonics line");
  CHECK(fits(&ui), "both notices fit");
}

static void chart(void) {
  ui_state_t ui = from_home(HOME_CHART);
  ui.sweep = (sweep_t){.start = 7000000, .stop = 7300000, .step = 1};
  ui.focus = SWEEP_STEP + 2;  // Chart
  ev(&ui, UI_PRESS);
  CHECK(ui.screen == SCREEN_SWEEP && strcmp(swept, "7000000-7300000") == 0, "Chart: sweeps Start to Stop (%s)", swept);
  uint32_t a, b;
  CHECK(controls_sweep_range(&ui, &a, &b) && a == 7000000 && b == 7300000, "the firmware takes sweeps of that range");
  CHECK(starting(&ui, "Sweeping") && shown(&ui, "7 MHz-7.3 MHz"), "before a sweep: Sweeping, the range as title");
  CHECK(!shown(&ui, "Dipole") && shown(&ui, "Back") && shown(&ui, "Smith"), "Back and the switch; no antenna type");
  float g[TUNE_POINTS][2];
  for (unsigned i = 0; i < TUNE_POINTS; i++) {  // the dip near the bottom end: point 10 is 50 ohm
    const float d = fabsf((float)i - 10.0f) / 100.0f;
    g[i][0] = d; g[i][1] = 0;
  }
  controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
  CHECK(ui.tune.cursor == 50, "the cursor starts in the middle (%u)", ui.tune.cursor);
  CHECK(shown(&ui, "Best SWR 1.00 at 7.03 MHz"), "the best SWR and where, one line");
  CHECK(shown(&ui, "Cursor 7.15 MHz"), "the cursor's frequency");
  CHECK(shown(&ui, "SWR 2.33  117+j0 ohm"), "its SWR and R + jX (S11 0.4: 50 x 1.4 / 0.6)");
  CHECK(!starting(&ui, "Shorten") && !starting(&ui, "Lengthen") && !starting(&ui, "In the band"), "no trim advice");
  CHECK(shown(&ui, "7") && shown(&ui, "7.3"), "the graph's ends labeled");
  CHECK(fits(&ui), "the SWR chart fits");
  for (unsigned i = 0; i < 60; i++) ev(&ui, UI_LEFT);
  CHECK(ui.tune.cursor == 0 && shown(&ui, "Cursor 7 MHz"), "the cursor goes to the sweep's start (%u)", ui.tune.cursor);
  for (unsigned i = 0; i < 120; i++) ev(&ui, UI_RIGHT);
  CHECK(ui.tune.cursor == 100 && shown(&ui, "Cursor 7.3 MHz"), "and its end");
  ev(&ui, UI_PRESS);
  CHECK(lit(&ui, "Back"), "press: Back lit");
  ev(&ui, UI_RIGHT);
  ev(&ui, UI_RIGHT);
  CHECK(ui.focus == CHART_FOCUS_SWITCH, "right stops at the switch: there's no type button");
  ev(&ui, UI_PRESS);
  CHECK(ui.smith && ui.screen == SCREEN_SWEEP && shown(&ui, "SWR") && shown(&ui, "Cursor 7.3 MHz"), "the switch: the Smith chart, cursor kept");
  CHECK(fits(&ui), "the Smith chart fits");
  const unsigned before = stops;
  touch_text(&ui, "Back");
  CHECK(ui.screen == SCREEN_SWEEP_SETUP && lit(&ui, "Chart") && stops == before + 1, "Back: the setup on Chart, the sweep stopped");
  CHECK(!controls_sweep_range(&ui, &a, &b), "the setup takes no sweeps");
  touch_text(&ui, "Back");
  ui.focus = 0;
  for (unsigned i = 0; i < HOME_CHART; i++) ev(&ui, UI_RIGHT);
  ev(&ui, UI_PRESS);
  CHECK(ui.sweep.start == 7000000 && ui.sweep.stop == 7300000, "the range is remembered");

  // A restricted range: its notice is the bottom line. A cursor on no reading says so.
  ui.sweep = (sweep_t){.start = 50000, .stop = 900000000, .step = 3};
  ui.focus = SWEEP_STEP + 2;
  ev(&ui, UI_PRESS);
  g[50][0] = NAN;
  controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
  CHECK(starting(&ui, "Restricted band"), "a restricted range: the notice");
  CHECK(shown(&ui, "No reading here"), "the cursor on no reading");
  CHECK(shown(&ui, "50 kHz-900 MHz") && fits(&ui), "the title and all of it fit");
  ui.smith = true;
  CHECK(fits(&ui), "the Smith chart too");

  ui.ops = &no_sweeps;  // sweeps gone (can't happen on the NanoVNA): off the chart, not stuck on it
  ev(&ui, UI_RIGHT);
  CHECK(ui.screen != SCREEN_SWEEP && ui.screen != SCREEN_SWEEP_SETUP, "no sweeps: not on the chart");
}

// The number pad's typing rules and the number's check (user 2026-12-19: a number pad where a frequency is set;
// MHz only). Up to 4 digits before the point (2700 is the most) and 6 after (1 Hz); one point.
static const char *typed(const char *keys) {
  static char text[SWEEP_PAD_LEN];
  text[0] = 0;
  for (const char *k = keys; *k; k++) sweep_pad_key(text, *k);
  return text;
}
static void the_pad_arithmetic(void) {
  CHECK(strcmp(typed("7.074"), "7.074") == 0, "digits and a point");
  CHECK(strcmp(typed("146.52"), "146.52") == 0, "146.52");
  CHECK(strcmp(typed(".5"), "0.5") == 0, "a point first: 0.");
  CHECK(strcmp(typed("7..0"), "7.0") == 0, "one point only");
  CHECK(strcmp(typed("007"), "7") == 0, "no leading zeros");
  CHECK(strcmp(typed("0.0006"), "0.0006") == 0, "a zero before the point stays");
  CHECK(strcmp(typed("12345"), "1234") == 0, "4 digits before the point at most");
  CHECK(strcmp(typed("1.1234567"), "1.123456") == 0, "6 after it at most (1 Hz)");
  CHECK(strcmp(typed("7.07<"), "7.0") == 0, "< deletes the last");
  CHECK(strcmp(typed("<<<"), "") == 0, "deleting past the start: empty, no harm");
  CHECK(strcmp(typed("7x?-"), "7") == 0, "other keys ignored");

  sweep_t sw;
  sweep_init(&sw);  // 50 kHz to 900 MHz
  uint32_t hz = 0;
  CHECK(sweep_pad_value(&sw, SWEEP_START, "7.074", &hz) == SWEEP_PAD_OK && hz == 7074000, "7.074 MHz is 7074000 Hz (%u)", (unsigned)hz);
  CHECK(sweep_pad_value(&sw, SWEEP_START, "0.0006", &hz) == SWEEP_PAD_OK && hz == 600, "0.0006 MHz: 600 Hz, the lowest");
  CHECK(sweep_pad_value(&sw, SWEEP_START, "0.000599", &hz) == SWEEP_PAD_RANGE, "599 Hz: under the limit");
  CHECK(sweep_pad_value(&sw, SWEEP_STOP, "2700", &hz) == SWEEP_PAD_OK && hz == SWEEP_MAX_HZ, "2700 MHz: the highest");
  CHECK(sweep_pad_value(&sw, SWEEP_STOP, "2700.000001", &hz) == SWEEP_PAD_RANGE, "a hertz over: refused");
  CHECK(sweep_pad_value(&sw, SWEEP_STOP, "9999", &hz) == SWEEP_PAD_RANGE, "9999 MHz: over (no overflow)");
  CHECK(sweep_pad_value(&sw, SWEEP_START, "", &hz) == SWEEP_PAD_EMPTY, "nothing typed");
  CHECK(sweep_pad_value(&sw, SWEEP_START, "0.", &hz) == SWEEP_PAD_RANGE, "0 Hz: under the limit");
  CHECK(sweep_pad_value(&sw, SWEEP_START, "899.999", &hz) == SWEEP_PAD_OK, "Start 1 kHz under Stop: fine");
  CHECK(sweep_pad_value(&sw, SWEEP_START, "899.9995", &hz) == SWEEP_PAD_ORDER, "Start closer to Stop than 1 kHz: refused");
  CHECK(sweep_pad_value(&sw, SWEEP_START, "1000", &hz) == SWEEP_PAD_ORDER, "Start over Stop: refused");
  CHECK(sweep_pad_value(&sw, SWEEP_STOP, "0.051", &hz) == SWEEP_PAD_OK, "Stop 1 kHz over Start: fine");
  CHECK(sweep_pad_value(&sw, SWEEP_STOP, "0.0505", &hz) == SWEEP_PAD_ORDER, "Stop under Start + 1 kHz: refused");
}

// The pad on the screen: a tap on Start's or Stop's value opens it; keys type, OK sets, Cancel leaves it alone.
static void tap_on(ui_state_t *ui, const char *text) { touch_text(ui, text); }
static void the_pad_screen(void) {
  ui_state_t ui = from_home(HOME_CHART);
  touch_text(&ui, "900 MHz");  // Stop's value
  CHECK(ui.screen == SCREEN_KEYPAD, "a tap on Stop's value opens the number pad");
  CHECK(shown(&ui, "Stop (MHz)") != NULL, "titled with what it sets, in MHz");
  CHECK(shown(&ui, "Now 900 MHz") != NULL, "says what it is now");
  CHECK(fits(&ui), "the pad fits");
  static const char *const keys[] = {"7", "8", "9", "4", "5", "6", "1", "2", "3", ".", "0", "Del", "Cancel", "OK"};
  for (unsigned k = 0; k < sizeof keys / sizeof keys[0]; k++) {
    const sim_text_t *t = shown(&ui, keys[k]);
    CHECK(t != NULL, "key %s", keys[k]);
  }
  tap_on(&ui, "1"); tap_on(&ui, "4"); tap_on(&ui, "6"); tap_on(&ui, "."); tap_on(&ui, "5"); tap_on(&ui, "2");
  CHECK(shown(&ui, "146.52 MHz") != NULL, "what's typed, with its unit");
  CHECK(fits(&ui), "fits with a number typed");
  tap_on(&ui, "OK");
  CHECK(ui.screen == SCREEN_SWEEP_SETUP && ui.sweep.stop == 146520000 && ui.focus == SWEEP_STOP,
        "OK: Stop 146.52 MHz, back on the setup, Stop lit (%u)", (unsigned)ui.sweep.stop);
  CHECK(shown(&ui, "146.52 MHz") != NULL, "the setup shows it");

  touch_text(&ui, "50 kHz");  // Start's value
  tap_on(&ui, "2"); tap_on(&ui, "0"); tap_on(&ui, "0");
  tap_on(&ui, "OK");
  CHECK(ui.screen == SCREEN_KEYPAD && ui.sweep.start == SWEEP_FIRST_START, "Start over Stop: refused, still on the pad");
  CHECK(shown(&ui, "Must be under Stop") != NULL, "saying why");
  CHECK(fits(&ui), "the reason fits");
  tap_on(&ui, "Del"); tap_on(&ui, "Del"); tap_on(&ui, "Del");
  CHECK(shown(&ui, "Must be under Stop") == NULL, "typing clears the reason");
  tap_on(&ui, "OK");
  CHECK(shown(&ui, "Type a frequency") != NULL, "OK with nothing typed: says to type one");
  tap_on(&ui, "Cancel");
  CHECK(ui.screen == SCREEN_SWEEP_SETUP && ui.sweep.start == SWEEP_FIRST_START && ui.focus == SWEEP_START,
        "Cancel: back, Start unchanged and lit");

  touch_text(&ui, "Start");  // the label: lit for the jog, no pad
  CHECK(ui.screen == SCREEN_SWEEP_SETUP && ui.focus == SWEEP_START, "a tap on the label only lights the row");
  touch_text(&ui, "1 MHz");  // Step's value: a list, no pad
  CHECK(ui.screen == SCREEN_SWEEP_SETUP && ui.focus == SWEEP_STEP, "Step's value: no pad, only lit");

  ui = from_home(HOME_CHART);  // the same by the jog: turn moves the highlight, press types
  touch_text(&ui, "900 MHz");
  CHECK(ui.focus == 0, "the jog starts on the first key, 7");
  ev(&ui, UI_PRESS);              // 7
  ev(&ui, UI_RIGHT); ev(&ui, UI_RIGHT); ev(&ui, UI_RIGHT); ev(&ui, UI_RIGHT); ev(&ui, UI_RIGHT); ev(&ui, UI_RIGHT);
  ev(&ui, UI_RIGHT); ev(&ui, UI_RIGHT); ev(&ui, UI_RIGHT);  // to "."
  ev(&ui, UI_PRESS);
  ev(&ui, UI_RIGHT);              // 0
  ev(&ui, UI_PRESS);
  CHECK(shown(&ui, "7.0 MHz") != NULL, "7.0 typed with the jog");
  for (int i = 0; i < 20; i++) ev(&ui, UI_RIGHT);  // stops at the last: OK
  CHECK(lit(&ui, "OK"), "the jog stops on OK");
  ev(&ui, UI_PRESS);
  CHECK(ui.screen == SCREEN_SWEEP_SETUP && ui.sweep.stop == 7000000, "OK by the jog: Stop 7 MHz");
}

int main(void) {
  the_arithmetic();
  home();
  setup_screen();
  minus_and_plus();
  the_pad_arithmetic();
  the_pad_screen();
  setup_notes();
  chart();
  if (failures) { printf("%d failed\n", failures); return 1; }
  printf("sweep: all ok\n");
  return 0;
}
