/* The simulator: draws every screen in every state, saves each as a BMP, and fails if any text overlaps or
 * runs off the screen. Usage: sim <output folder>   (make -C matchet sim) */
#include <stdio.h>
#include "sim.h"
#include "../ui/check.h"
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
static const cal_verdict_t verdicts[] = {MEASURED, READS_LIKE_OPEN, READS_LIKE_SHORT, READS_LIKE_LOAD, MEASURE_FAILED};
static unsigned next_verdict = 0;
static bool save_ok = true;
static cal_verdict_t sim_measure(standard_t s, uint32_t a, uint32_t b) {
  (void)s; (void)a; (void)b;
  return next_verdict < sizeof verdicts / sizeof verdicts[0] ? verdicts[next_verdict++] : MEASURED;
}
static bool sim_save(unsigned slot, uint32_t a, uint32_t b) { (void)slot; (void)a; (void)b; return save_ok; }
static void sim_cancel(void) {}
static void sim_tune(uint32_t a, uint32_t b) { (void)a; (void)b; }
static const nanovna_ops_t sim_ops = {.measure = sim_measure, .save = sim_save, .cancel = sim_cancel, .tune = sim_tune};

static void press(ui_state_t *ui) { controls_event(ui, (ui_event_t){.kind = UI_PRESS}); }
static void right(ui_state_t *ui) { controls_event(ui, (ui_event_t){.kind = UI_RIGHT}); }

// The wizard for one preset, with the jog alone: every range on the list, then its own sweep's slot, each
// step and each wrong-part message, and the done screen.
static unsigned wizard(unsigned preset, const char *folder, bool saves) {
  ui_state_t ui;
  char name[64];
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  ui.selected = preset;
  press(&ui);
  right(&ui);  // Tune
  right(&ui);  // Chart
  right(&ui);  // Calibrate
  snprintf(name, sizeof name, "cal-%02u-detail", preset); shot(&ui, folder, name); shots++;
  press(&ui);
  for (unsigned r = 0; r <= CAL_RANGE_COUNT; r++) {
    while (ui.focus > r) controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
    while (ui.focus < r) right(&ui);
    snprintf(name, sizeof name, "cal-%02u-range-%u", preset, r); shot(&ui, folder, name); shots++;
  }
  controls_event(&ui, (ui_event_t){.kind = UI_LEFT});  // the one-band slot
  press(&ui);
  next_verdict = 1;  // a wrong part of each kind, a failed sweep, then measured
  save_ok = saves;
  for (unsigned i = 0; ui.screen == SCREEN_CAL_STEP && i < 16; i++) {
    snprintf(name, sizeof name, "cal-%02u-step-%02u", preset, i); shot(&ui, folder, name); shots++;
    press(&ui);
  }
  snprintf(name, sizeof name, "cal-%02u-done", preset); shot(&ui, folder, name); shots++;
  return shots;
}

// Tune Mode for one preset: before the first sweep, the dip below, in and above the band with the cursor at
// both ends, no reading at all, and off the scale.
static unsigned tune(unsigned preset, const char *folder) {
  ui_state_t ui;
  char name[64];
  float g[TUNE_POINTS][2];  // gamma on the real axis for SWR s: (s - 1) / (s + 1)
  unsigned shots = 0;
  controls_init(&ui, &sim_ops);
  ui.selected = preset;
  press(&ui);
  right(&ui);
  press(&ui);
  snprintf(name, sizeof name, "tune-%02u-start", preset); shot(&ui, folder, name); shots++;
  const unsigned dips[] = {0, 50, 100};
  for (unsigned d = 0; d < 3; d++) {
    for (unsigned i = 0; i < TUNE_POINTS; i++) {
      const float s = 1.1f + 0.2f * (float)(i > dips[d] ? i - dips[d] : dips[d] - i);
      g[i][0] = (s - 1.0f) / (s + 1.0f);
      g[i][1] = 0.1f * (float)((int)i - 50) / 50.0f;  // some reactance, for the Smith chart
    }
    controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
    for (int i = 0; i < TUNE_POINTS; i++) controls_event(&ui, (ui_event_t){.kind = d == 1 ? UI_LEFT : UI_RIGHT});
    snprintf(name, sizeof name, "tune-%02u-dip-%u", preset, d); shot(&ui, folder, name); shots++;
  }
  for (unsigned i = 0; i < TUNE_POINTS; i++) g[i][0] = g[i][1] = 0.0f / 0.0f;
  controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
  snprintf(name, sizeof name, "tune-%02u-none", preset); shot(&ui, folder, name); shots++;
  for (unsigned i = 0; i < TUNE_POINTS; i++) { g[i][0] = 1.0f; g[i][1] = 0.0f; }
  controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
  snprintf(name, sizeof name, "tune-%02u-off-scale", preset); shot(&ui, folder, name); shots++;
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
  ui.selected = preset;
  press(&ui);
  right(&ui);
  right(&ui);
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
  controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
  if (set == CHECK_HF) controls_event(&ui, (ui_event_t){.kind = UI_LEFT});
  snprintf(name, sizeof name, "check-%u-list", set); shot(&ui, folder, name); shots++;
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

// Every path so far, with the jog alone: down the list, opening each preset and coming back.
int main(int argc, char **argv) {
  if (argc != 2) { fprintf(stderr, "usage: sim <output folder>\n"); return 2; }
  ui_state_t ui;
  controls_init(&ui, NULL);
  unsigned screens = 0;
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
  for (unsigned i = 0; i < PRESET_COUNT; i++) screens += tune(i, argv[1]);
  for (unsigned i = 0; i < PRESET_COUNT; i++) screens += chart(i, argv[1]);  // 160m: a failed save
  screens += check(CHECK_HF, argv[1]) + check(CHECK_VHF, argv[1]);
  printf("%s: %u screens\n", failures ? "FAILED" : "ok", screens);
  return failures ? 1 : 0;
}
