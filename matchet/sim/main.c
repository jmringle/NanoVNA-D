/* The simulator: draws every screen in every state, saves each as a BMP, and fails if any text overlaps or
 * runs off the screen. Usage: sim <output folder>   (make -C matchet sim) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim.h"
#include "../ui/check.h"
#include "../ui/screens.h"
#include "../ui/transformer.h"
#include "../ui/cable.h"
#include "../ui/sweep.h"
#include <math.h>
#include "../ui/ui.h"
#include "../tables.h"
#include "../ui/cal_ranges.h"

static int failures = 0;

static void shot(const ui_state_t *ui, const char *folder, const char *name) {
  char why[160], path[512];
  sim_clear();
  controls_draw(ui);
  if (!sim_check(why, sizeof why)) { failures++; printf("FAIL %s: %s\n", name, why); }
  snprintf(path, sizeof path, "%s/%s.bmp", folder, name);
  if (!sim_save_bmp(path)) { failures++; printf("FAIL %s: couldn't write %s\n", name, path); }
}

// A fake NanoVNA for the wizard: answers with each verdict in turn, then saves (or fails to, on request).
static const cal_verdict_t verdicts[] = {MEASURED, READS_LIKE_OPEN, READS_LIKE_SHORT, READS_LIKE_LOAD, MEASURE_FAILED,
                                         MEASURED, MEASURED, NOTHING_ARRIVES};
static unsigned next_verdict = 0;
static bool save_ok = true;
static cal_verdict_t sim_measure(standard_t s, uint32_t a, uint32_t b) {
  (void)s; (void)a; (void)b;
  return next_verdict < sizeof verdicts / sizeof verdicts[0] ? verdicts[next_verdict++] : MEASURED;
}
static bool sim_save(unsigned slot, uint32_t a, uint32_t b) { (void)slot; (void)a; (void)b; return save_ok; }
static void sim_cancel(void) {}
static void sim_tune(uint32_t a, uint32_t b) { (void)a; (void)b; }
static void sim_touch_cal(void) {}
static void sim_dfu(void) {}
// Slots: the even ones hold 1.8-30 MHz, the odd ones are empty; the calibration in use isn't from a slot, so
// the first step shows the warning.
static bool sim_slot(unsigned slot, uint32_t *a, uint32_t *b) { *a = 1800000; *b = 30000000; return slot % 2 == 0; }
static int sim_slot_in_use(void) { return -1; }
static bool sim_has_thru;  // the choke and loss tests: whether the calibration corrects PORT 2
static bool sim_thru(uint32_t start, uint32_t stop) { (void)start; (void)stop; return sim_has_thru; }
static const nanovna_ops_t sim_ops = {.measure = sim_measure, .save = sim_save, .cancel = sim_cancel, .tune = sim_tune,
                                      .slot = sim_slot, .slot_in_use = sim_slot_in_use, .thru = sim_thru};

static void press(ui_state_t *ui) { controls_event(ui, (ui_event_t){.kind = UI_PRESS}); }
static void right(ui_state_t *ui) { controls_event(ui, (ui_event_t){.kind = UI_RIGHT}); }

// The wizard for one preset, with the jog alone: every range on the list, then its own sweep's slot, each
// step and each wrong-part message, and the done screen.
static unsigned wizard(unsigned preset, const char *folder, bool saves) {
  ui_state_t ui;
  char name[64];
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  press(&ui);  // Home: Bands
  ui.selected = preset;
  press(&ui);
  right(&ui);  // Chart
  right(&ui);  // Calibrate
  snprintf(name, sizeof name, "cal-%02u-detail", preset); shot(&ui, folder, name); shots++;
  press(&ui);  // which slot to save the band's own calibration in (user 2026-12-17)
  if (ui.screen != SCREEN_CAL_SLOT) {  // the detail screen's buttons changed: this path must follow them
    fprintf(stderr, "sim: Calibrate didn't ask for a slot (screen %d)\n", (int)ui.screen);
    exit(1);
  }
  const unsigned offered = ui.focus;
  for (unsigned s = 0; s <= CAL_RANGE_COUNT; s++) {  // each slot lit, then Cancel
    while (ui.focus > s) controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
    while (ui.focus < s) right(&ui);
    snprintf(name, sizeof name, "cal-%02u-slot-%u", preset, s); shot(&ui, folder, name); shots++;
  }
  while (ui.focus > offered) controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
  press(&ui);  // the slot offered: step 1
  next_verdict = 1;  // a wrong part of each kind, a failed sweep, then measured
  save_ok = saves;
  for (unsigned i = 0; ui.screen == SCREEN_CAL_STEP && i < 16; i++) {
    snprintf(name, sizeof name, "cal-%02u-step-%02u", preset, i); shot(&ui, folder, name); shots++;
    press(&ui);
  }
  snprintf(name, sizeof name, "cal-%02u-done", preset); shot(&ui, folder, name); shots++;
  return shots;
}

// Settings, Calibrate a range: the wide ranges' list, each row focused (Cancel last).
static unsigned ranges(const char *folder) {
  ui_state_t ui;
  char name[64];
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  for (int i = 0; i < 8; i++) right(&ui);  // Home: Settings, the last
  press(&ui);
  press(&ui);  // Calibrate a range, the first
  if (ui.screen != SCREEN_CAL_RANGE) {
    fprintf(stderr, "sim: Settings didn't open the calibration ranges (screen %d)\n", (int)ui.screen);
    exit(1);
  }
  for (unsigned r = 0; r <= CAL_RANGE_ONE_BAND; r++) {
    while (ui.focus < r) right(&ui);
    snprintf(name, sizeof name, "cal-range-%u", r); shot(&ui, folder, name); shots++;
  }
  return shots;
}

// Charts for one preset: both charts with the cursor at each end of the band and each button focused, no
// reading, and nothing attached.
static unsigned chart(unsigned preset, const char *folder) {
  ui_state_t ui;
  char name[64];
  float g[TUNE_POINTS][2];
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  press(&ui);  // Home: Bands
  ui.selected = preset;
  press(&ui);
  right(&ui);  // Back, Chart
  press(&ui);
  for (unsigned i = 0; i < TUNE_POINTS; i++) {  // a dip at point 40, swinging from capacitive to inductive
    const float s = 1.1f + 0.08f * (float)(i > 40 ? i - 40 : 40 - i);
    g[i][0] = (s - 1.0f) / (s + 1.0f);
    g[i][1] = 0.4f * (float)((int)i - 40) / 60.0f;
  }
  controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
  for (int smith = 0; smith < 2; smith++) {
    const char *kind = smith ? "smith" : "swr";
    for (int i = 0; i < TUNE_POINTS; i++) controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
    snprintf(name, sizeof name, "chart-%02u-%s-first", preset, kind); shot(&ui, folder, name); shots++;
    for (int i = 0; i < TUNE_POINTS; i++) right(&ui);
    snprintf(name, sizeof name, "chart-%02u-%s-last", preset, kind); shot(&ui, folder, name); shots++;
    press(&ui);  // Back focused
    snprintf(name, sizeof name, "chart-%02u-%s-back", preset, kind); shot(&ui, folder, name); shots++;
    right(&ui);  // the switch focused
    snprintf(name, sizeof name, "chart-%02u-%s-switch", preset, kind); shot(&ui, folder, name); shots++;
    press(&ui);  // switch
  }
  float none[TUNE_POINTS][2];
  for (unsigned i = 0; i < TUNE_POINTS; i++) none[i][0] = none[i][1] = 0.0f / 0.0f;
  controls_sweep(&ui, (const float (*)[2])none, TUNE_POINTS);
  snprintf(name, sizeof name, "chart-%02u-none", preset); shot(&ui, folder, name); shots++;
  for (unsigned i = 0; i < TUNE_POINTS; i++) { none[i][0] = 1.0f; none[i][1] = 0.0f; }
  controls_sweep(&ui, (const float (*)[2])none, TUNE_POINTS);
  snprintf(name, sizeof name, "chart-%02u-open", preset); shot(&ui, folder, name); shots++;
  // The Field view: its button focused, then each color and no reading (every point the same SWR)
  ui.focus = CHART_FOCUS_FIELD;
  snprintf(name, sizeof name, "chart-%02u-field-button", preset); shot(&ui, folder, name); shots++;
  press(&ui);
  static const struct { float swr; const char *kind; } fields[] = {{1.2f, "good"}, {2.5f, "close"}, {5.0f, "high"}, {-1, "none"}};
  for (unsigned f = 0; f < sizeof fields / sizeof fields[0]; f++) {
    for (unsigned i = 0; i < TUNE_POINTS; i++) {
      none[i][0] = fields[f].swr < 0 ? 0.0f / 0.0f : (fields[f].swr - 1.0f) / (fields[f].swr + 1.0f);
      none[i][1] = fields[f].swr < 0 ? 0.0f / 0.0f : 0.0f;
    }
    controls_sweep(&ui, (const float (*)[2])none, TUNE_POINTS);
    snprintf(name, sizeof name, "field-%02u-%s", preset, fields[f].kind); shot(&ui, folder, name); shots++;
  }
  return shots;
}

// Antenna Check for one set: the list with its row lit, waiting, each band's verdict as it comes in (good,
// OK, dip below, dip above, nothing attached, no reading, in turn), then each row and button focused.
static unsigned check(unsigned set, const char *folder) {
  ui_state_t ui;
  char name[64];
  float g[TUNE_POINTS][2];
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  right(&ui);  // Home: Check all bands
  press(&ui);
  if (set == CHECK_VHF) right(&ui);
  snprintf(name, sizeof name, "check-%u-menu", set); shot(&ui, folder, name); shots++;
  press(&ui);
  snprintf(name, sizeof name, "check-%u-waiting", set); shot(&ui, folder, name); shots++;
  for (unsigned b = 0; b < ui.check.count; b++) {
    const unsigned kind = b % 6;
    for (unsigned i = 0; i < TUNE_POINTS; i++) {
      const float ramp = 1.1f + 0.05f * (float)(kind == 2 ? i : TUNE_POINTS - 1 - i);
      const float s = kind == 0 ? 1.2f : kind == 1 ? 2.2f : kind < 4 ? ramp : kind == 4 ? 1.0e9f : 0.0f / 0.0f;
      g[i][0] = kind == 4 ? 1.0f : (s - 1.0f) / (s + 1.0f);
      g[i][1] = 0.0f;
    }
    controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
    snprintf(name, sizeof name, "check-%u-band-%02u", set, b); shot(&ui, folder, name); shots++;
  }
  for (unsigned i = 0; i < ui.check.count + 2u; i++) controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
  for (unsigned f = 0; f < ui.check.count + 2u; f++) {
    snprintf(name, sizeof name, "check-%u-focus-%02u", set, f); shot(&ui, folder, name); shots++;
    right(&ui);
  }
  return shots;
}

// The transformer test: the list's row, the setup with every ratio and resistor (and each button focused),
// then the result waiting, good, mixed, nothing on the output and no reading, for the ideal and a common resistor.
static float sim_swr(unsigned kind, unsigned i) {
  switch (kind) {
    case 0: return 1.05f + 0.003f * (float)i;          // good everywhere
    case 1: return 1.2f + 0.03f * (float)i;            // worse with frequency: red on the high bands
    case 2: return 39.0f;                              // nothing on the output
    default: return i % 2 ? 0.0f / 0.0f : 1.4f;        // some points unread
  }
}

static unsigned transformer(const char *folder) {
  ui_state_t ui;
  char name[64];
  float g[TUNE_POINTS][2];
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  right(&ui);
  right(&ui);  // Home: Test balun
  shot(&ui, folder, "transformer-home"); shots++;
  press(&ui);
  press(&ui);  // What (Transformer): on to Ratio
  for (unsigned r = 0; r < TRANSFORMER_RATIOS; r++) {
    press(&ui);  // on to Resistor
    for (unsigned i = 0; i < transformer_resistors(r); i++) {
      snprintf(name, sizeof name, "transformer-setup-%u-%u", r, i); shot(&ui, folder, name); shots++;
      right(&ui);  // the next resistor
    }
    press(&ui);  // Start
    controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
    controls_event(&ui, (ui_event_t){.kind = UI_LEFT});  // past Back: What
    press(&ui);  // Ratio
    right(&ui);  // the next ratio
  }
  press(&ui);
  press(&ui);
  shot(&ui, folder, "transformer-setup-start"); shots++;
  controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
  shot(&ui, folder, "transformer-setup-back"); shots++;
  for (unsigned pick = 0; pick < 2; pick++) {  // 49:1 with its ideal 2450, then with 2200
    ui.transformer.ratio = 3;
    ui.transformer.resistor = (uint8_t)pick;
    ui.screen = SCREEN_TRANSFORMER_SETUP;
    ui.focus = SETUP_FOCUS_START;
    press(&ui);
    snprintf(name, sizeof name, "transformer-%u-waiting", pick); shot(&ui, folder, name); shots++;
    for (unsigned kind = 0; kind < 4; kind++) {
      for (unsigned i = 0; i < TUNE_POINTS; i++) {
        const float s = sim_swr(kind, i);
        g[i][0] = s != s ? s : (s - 1.0f) / (s + 1.0f);
        g[i][1] = s != s ? s : 0.0f;
      }
      controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
      snprintf(name, sizeof name, "transformer-%u-result-%u", pick, kind); shot(&ui, folder, name); shots++;
    }
  }
  return shots;
}

// Test balun's choke and loss: the setup for each What with and without a THRU, then each result waiting,
// read (every rating; loss, ~0, gain? and over 40), nothing arriving, and a bad point.
static unsigned balun(const char *folder) {
  static const char *const whats[] = {"transformer", "choke", "loss", "pair"};
  char name[64];
  static float g[TUNE_POINTS][2];
  unsigned shots = 0;
  for (unsigned thru = 0; thru < 2; thru++) {
    sim_has_thru = thru;
    ui_state_t ui;
    controls_init(&ui, &sim_ops);
    right(&ui);
    right(&ui);
    press(&ui);  // Test balun, What lit
    for (unsigned what = 0; what < BALUN_WHATS; what++) {
      snprintf(name, sizeof name, "balun-setup-%s-thru%u", whats[what], thru); shot(&ui, folder, name); shots++;
      right(&ui);
    }
  }
  for (unsigned what = BALUN_CHOKE; what < BALUN_WHATS; what++) {
    for (unsigned thru = 0; thru < 2; thru++) {
      sim_has_thru = thru;
      ui_state_t ui;
      controls_init(&ui, &sim_ops);
      ui.transformer.what = (uint8_t)what;
      ui.screen = SCREEN_TRANSFORMER_SETUP;
      ui.focus = SETUP_FOCUS_START;
      press(&ui);
      snprintf(name, sizeof name, "balun-%s-thru%u-waiting", whats[what], thru); shot(&ui, folder, name); shots++;
      for (unsigned kind = 0; kind < 4; kind++) {
        for (unsigned i = 0; i < TUNE_POINTS; i++) {
          // 0: a choke from 5 ohms to 20 kilohms (every rating); 1: 0.3 dB of gain to 45 dB of loss; 2: nothing
          // arrives; 3: every other point unread.
          const float z = 5.0f * powf(4000.0f, (float)i / (TUNE_POINTS - 1)), db = -0.3f + 0.45f * (float)i;
          const float size = kind == 1 ? powf(10.0f, -db / 20.0f) : kind == 2 ? 0.005f : 100.0f / (100.0f + z);
          g[i][0] = kind == 3 && i % 2 ? NAN : size;
          g[i][1] = 0.0f;
        }
        controls_sweep_s21(&ui, (const float (*)[2])g, TUNE_POINTS);
        snprintf(name, sizeof name, "balun-%s-thru%u-result-%u", whats[what], thru, kind); shot(&ui, folder, name); shots++;
      }
    }
  }
  return shots;
}

// The cable check: Home's button, the setup with each coax and length, the result waiting, open, short,
// no echo, rough, too long and no reading.
static unsigned cable(const char *folder) {
  ui_state_t ui;
  char name[64];
  static float g[TUNE_POINTS][2];
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  for (int i = 0; i < 3; i++) right(&ui);
  shot(&ui, folder, "cable-home"); shots++;
  press(&ui);
  for (unsigned c = 0; c < CABLE_COAXES; c++) {
    snprintf(name, sizeof name, "cable-setup-coax-%u", c); shot(&ui, folder, name); shots++;
    right(&ui);
  }
  press(&ui);
  for (unsigned l = 0; l < CABLE_LONGESTS; l++) {
    snprintf(name, sizeof name, "cable-setup-longest-%u", l); shot(&ui, folder, name); shots++;
    right(&ui);
  }
  press(&ui);
  shot(&ui, folder, "cable-setup-start"); shots++;
  press(&ui);
  shot(&ui, folder, "cable-waiting"); shots++;
  const uint32_t stop = cable_stop(ui.cable.coax, ui.cable.longest);
  for (unsigned kind = 0; kind < 6; kind++) {  // 32.8 ft open, short, no echo, rough, far too long, no reading
    for (unsigned i = 0; i < TUNE_POINTS; i++) {
      const float f = (float)CABLE_START + (float)(stop - CABLE_START) * (float)i / 100.0f;
      const float meters = kind == 4 ? 400.0f : 10.0f, a = kind == 2 ? 0.1f : 0.9f;
      float ph = -4.0f * 3.14159265f * f * meters / (0.66f * 299792458.0f) + (kind == 1 ? 3.14159265f : 0.0f);
      if (kind == 3) ph += i % 2 ? 0.4f : -0.4f;
      g[i][0] = kind == 5 ? 0.0f / 0.0f : a * cosf(ph);
      g[i][1] = kind == 5 ? 0.0f : a * sinf(ph);
    }
    controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
    snprintf(name, sizeof name, "cable-result-%u", kind); shot(&ui, folder, name); shots++;
  }
  right(&ui);  // Back -> Echoes
  shot(&ui, folder, "cable-result-switch"); shots++;
  press(&ui);
  // Echoes: open, short, a fault partway, a load with a fault, no reading (each: amplitude and meters).
  static const float parts[5][2][2] = {{{0.89f, 10}, {0, 0}}, {{-0.89f, 10}, {0, 0}}, {{0.3f, 4}, {0.8f, 10}},
                                       {{0.05f, 10}, {0.25f, 6}}, {{0, 0}, {0, 0}}};
  for (unsigned kind = 0; kind < 5; kind++) {
    for (unsigned i = 0; i < TUNE_POINTS; i++) {
      const float f = (float)CABLE_START + (float)(stop - CABLE_START) * (float)i / 100.0f;
      float re = 0, im = 0;
      for (unsigned k = 0; k < 2; k++) {
        const float ph = -4.0f * 3.14159265f * f * parts[kind][k][1] / (0.66f * 299792458.0f);
        re += parts[kind][k][0] * cosf(ph);
        im += parts[kind][k][0] * sinf(ph);
      }
      g[i][0] = kind == 4 ? 0.0f / 0.0f : re;
      g[i][1] = im;
    }
    controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
    snprintf(name, sizeof name, "cable-echoes-%u", kind); shot(&ui, folder, name); shots++;
  }
  return shots;
}

// Every path so far, with the jog alone: down the list, opening each preset and coming back.
// Home's charts over any range (criterion 8): Home with six buttons, the setup with each option and button
// lit, a limit hit, the harmonics line, a restricted range, then both charts for a few ranges, with the
// cursor at each end, on a reading and on none.
static unsigned sweep_charts(const char *folder) {
  static const sweep_t ranges[] = {
    {7000000, 7300000, 1},                  // 40 m: no notices
    {50000, 900000000, 3},                  // the first range: restricted, harmonics
    {SWEEP_MIN_HZ, SWEEP_MIN_HZ + 1000, 0}, // the narrowest at the bottom
    {2698999000u, SWEEP_MAX_HZ, 0},         // long values at the top
    {999000, 2699999000u, 0},               // the longest title
  };
  ui_state_t ui;
  char name[64];
  float g[TUNE_POINTS][2];
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  for (unsigned i = 0; i < 4; i++) right(&ui);
  shot(&ui, folder, "sweep-home-chart"); shots++;
  press(&ui);
  for (unsigned f = 0; f < 5; f++) {  // Start, Stop, Step, then Chart, then left to Back
    snprintf(name, sizeof name, "sweep-setup-focus-%u", f); shot(&ui, folder, name); shots++;
    if (f < 3) press(&ui); else controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
  }
  controls_event(&ui, (ui_event_t){.kind = UI_LEFT});  // Start
  for (unsigned i = 0; i < 3; i++) controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
  shot(&ui, folder, "sweep-setup-limit"); shots++;
  {  // the number pad: empty, the longest number, each reason OK is refused, each key lit
    static const struct { const char *name, *typed; uint8_t says, focus, pad_for; } pads[] = {
        {"keypad-empty", "", SWEEP_PAD_OK, 0, SWEEP_START}, {"keypad-longest", "2700.123456", SWEEP_PAD_OK, 11, SWEEP_STOP},
        {"keypad-empty-ok", "", SWEEP_PAD_EMPTY, KEYPAD_OK, SWEEP_START},
        {"keypad-range", "2700.123456", SWEEP_PAD_RANGE, KEYPAD_OK, SWEEP_STOP},
        {"keypad-order-start", "1000", SWEEP_PAD_ORDER, KEYPAD_OK, SWEEP_START},
        {"keypad-order-stop", "0.0006", SWEEP_PAD_ORDER, KEYPAD_CANCEL, SWEEP_STOP}};
    ui_state_t pad = ui;
    for (unsigned i = 0; i < sizeof pads / sizeof pads[0]; i++) {
      pad.screen = SCREEN_KEYPAD;
      snprintf(pad.pad, sizeof pad.pad, "%s", pads[i].typed);
      pad.pad_says = pads[i].says;
      pad.focus = pads[i].focus;
      pad.pad_for = pads[i].pad_for;
      shot(&pad, folder, pads[i].name); shots++;
    }
  }
  for (unsigned r = 0; r < sizeof ranges / sizeof ranges[0]; r++) {
    for (unsigned smith = 0; smith < 2; smith++) {
      ui.screen = SCREEN_SWEEP_SETUP;
      ui.smith = smith;
      ui.sweep = ranges[r];
      ui.focus = SWEEP_FOCUS_CHART;
      snprintf(name, sizeof name, "sweep-%u-%u-setup", r, smith); shot(&ui, folder, name); shots++;
      press(&ui);
      snprintf(name, sizeof name, "sweep-%u-%u-waiting", r, smith); shot(&ui, folder, name); shots++;
      for (unsigned i = 0; i < TUNE_POINTS; i++) {  // a dip a third of the way, reactive away from it
        const float d = fabsf((float)i - 33.0f) / 110.0f;
        g[i][0] = d * 0.6f; g[i][1] = i % 17 == 5 ? NAN : d * 0.7f - 0.2f;
      }
      controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
      snprintf(name, sizeof name, "sweep-%u-%u-middle", r, smith); shot(&ui, folder, name); shots++;
      for (unsigned i = 0; i < 60; i++) controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
      snprintf(name, sizeof name, "sweep-%u-%u-start", r, smith); shot(&ui, folder, name); shots++;
      for (unsigned i = 0; i < 5; i++) right(&ui);  // point 5: no reading
      snprintf(name, sizeof name, "sweep-%u-%u-no-reading", r, smith); shot(&ui, folder, name); shots++;
      for (unsigned i = 0; i < 120; i++) right(&ui);
      snprintf(name, sizeof name, "sweep-%u-%u-end", r, smith); shot(&ui, folder, name); shots++;
      for (unsigned i = 0; i < TUNE_POINTS; i++) { g[i][0] = 0.995f; g[i][1] = 0.05f; }  // nothing attached
      controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
      snprintf(name, sizeof name, "sweep-%u-%u-open", r, smith); shot(&ui, folder, name); shots++;
      press(&ui);  // Back lit
      snprintf(name, sizeof name, "sweep-%u-%u-back", r, smith); shot(&ui, folder, name); shots++;
    }
  }
  return shots;
}

int main(int argc, char **argv) {
  if (argc != 2) { fprintf(stderr, "usage: sim <output folder>\n"); return 2; }
  ui_state_t ui;
  unsigned screens = 0;
  controls_init(&ui, &sim_ops);  // Home, each button lit
  for (unsigned i = 0; i < 4; i++) {
    char name[64];
    snprintf(name, sizeof name, "home-%u", i);
    shot(&ui, argv[1], name);
    right(&ui);
    screens++;
  }
  controls_init(&ui, NULL);
  shot(&ui, argv[1], "home-no-sweeps");
  press(&ui);  // Bands
  controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
  shot(&ui, argv[1], "presets-back");
  right(&ui);
  screens += 2;
  for (unsigned i = 0; i < PRESET_COUNT; i++) {
    char name[64];
    snprintf(name, sizeof name, "presets-%02u", i);
    shot(&ui, argv[1], name);
    controls_event(&ui, (ui_event_t){.kind = UI_PRESS});
    snprintf(name, sizeof name, "preset-%02u", i);
    shot(&ui, argv[1], name);
    controls_event(&ui, (ui_event_t){.kind = UI_PRESS});
    controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});
    screens += 2;
  }
  for (unsigned i = 0; i < PRESET_COUNT; i++) screens += wizard(i, argv[1], i != 0);
  screens += ranges(argv[1]);
  for (unsigned i = 0; i < PRESET_COUNT; i++) screens += chart(i, argv[1]);  // 160m: a failed save
  screens += check(CHECK_HF, argv[1]) + check(CHECK_VHF, argv[1]);
  screens += transformer(argv[1]);
  screens += balun(argv[1]);
  screens += cable(argv[1]);
  screens += sweep_charts(argv[1]);
  {  // the power-on screen, and Home's battery: none, full, half, the warning, empty
    char why[160];
    sim_clear();
    draw_splash();
    if (!sim_check(why, sizeof why)) { failures++; printf("FAIL splash: %s\n", why); }
    sim_save_bmp(strcat(strcpy((char[512]){0}, argv[1]), "/splash.bmp"));
    static const int16_t mv[] = {-1, 4180, 3700, 3290, 3150};
    for (unsigned i = 0; i < sizeof mv / sizeof mv[0]; i++) {
      ui_state_t ui;
      char name[32];
      controls_init(&ui, &sim_ops);
      ui.battery_mv = mv[i];
      snprintf(name, sizeof name, "home-battery-%u", i);
      shot(&ui, argv[1], name);
    }
    screens += 6;
  }
  {  // Settings (Settings criterion 6): Home with six buttons, Settings, the question with each button lit
    // As the unit: calibration too, so Settings has Calibrate a range first (the hardware check compares).
    static const nanovna_ops_t settings_ops = {.tune = sim_tune, .touch_cal = sim_touch_cal, .dfu = sim_dfu,
                                               .measure = sim_measure, .save = sim_save, .cancel = sim_cancel};
    ui_state_t ui;
    controls_init(&ui, &settings_ops);
    for (int i = 0; i < 6; i++) {  // the unit's Home, each button lit: the hardware check finds Home with these
      char name[32];
      snprintf(name, sizeof name, "home-full-%d", i);
      shot(&ui, argv[1], name);
      controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});
      screens++;
    }
    shot(&ui, argv[1], "settings-home");
    controls_event(&ui, (ui_event_t){.kind = UI_PRESS});
    shot(&ui, argv[1], "settings");
    controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});  // Touch calibration
    controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});  // Firmware update
    controls_event(&ui, (ui_event_t){.kind = UI_PRESS});
    shot(&ui, argv[1], "settings-dfu-back");
    controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});
    shot(&ui, argv[1], "settings-dfu-enter");
    screens += 4;
  }
  printf("%s: %u screens\n", failures ? "FAILED" : "ok", screens);
  return failures ? 1 : 0;
}
