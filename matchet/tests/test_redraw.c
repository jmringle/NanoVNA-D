/*
 * Repainting without a flash (Radio repo, matchet/docs/plans/handheld-ui.md, "Repainting without a flash"):
 *   make -C matchet redraw-test
 * Every step of each path: what's repainted over the last screen must be exactly what a whole redraw
 * shows, and must not blank the screen first.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/sweep.h"
#include "../ui/tune.h"
#include "../ui/ui.h"
#include "../tables.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static void fake_sweep(uint32_t a, uint32_t b) { (void)a; (void)b; }
static void fake_stop(void) {}
static unsigned next_verdict;  // the calibration answers in turn: reads like a SHORT, then measured
static cal_verdict_t fake_measure(standard_t s, uint32_t a, uint32_t b) {
  (void)s; (void)a; (void)b;
  return next_verdict++ % 2 ? MEASURED : READS_LIKE_SHORT;
}
static bool fake_save(unsigned slot, uint32_t a, uint32_t b) { (void)slot; (void)a; (void)b; return true; }
static void fake_cancel(void) {}
static bool fake_slot(unsigned slot, uint32_t *start, uint32_t *stop) { *start = 1800000; *stop = 30000000; return slot % 2 == 0; }
static int fake_slot_in_use(void) { return -1; }  // so the step screen's warning shows, then goes
static void fake_touch_cal(void) {}
static void fake_dfu(void) {}
static const nanovna_ops_t ops = {.tune = fake_sweep, .stop = fake_stop, .measure = fake_measure, .save = fake_save,
                                  .cancel = fake_cancel, .touch_cal = fake_touch_cal, .dfu = fake_dfu,
                                  .slot = fake_slot, .slot_in_use = fake_slot_in_use};

static color_t kept[SCREEN_H][SCREEN_W];
// A cursor step's flash, in pixels that go away and come back: before this fix, erasing and redrawing the
// whole trace, 750-1900; now only digits that changed are rewritten, 897 at worst (2026-12-15).
#define FLASH_LIMIT 1000
static unsigned steps;

// The LCD shows `before` (drawn whole); `after` is repainted over it, keeping what's unchanged.
static void same_as_whole(const ui_state_t *before, const ui_state_t *after, const char *what) {
  if (before->screen != after->screen) return;  // another screen: the firmware draws it whole
  steps++;
  sim_clear();
  controls_draw(before);
  sim_reset_painted();
  screens_keep(true);
  controls_draw(after);
  screens_keep(false);
  const unsigned long largest = sim_largest_fill();
  for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) kept[y][x] = sim_pixel(x, y);
  sim_clear();
  controls_draw(after);
  int bad = 0, bx = 0, by = 0;
  for (int y = 0; y < SCREEN_H; y++)
    for (int x = 0; x < SCREEN_W; x++)
      if (kept[y][x] != sim_pixel(x, y) && !bad++) { bx = x; by = y; }
  CHECK(!bad, "%s: %d pixels differ from a whole redraw (first at %d,%d)", what, bad, bx, by);
  CHECK(largest < (unsigned long)SCREEN_W * SCREEN_H / 2, "%s: blanks %lu pixels at once", what, largest);
}

static void walk(ui_state_t *ui, const ui_event_kind_t *events, unsigned n, const char *what) {
  for (unsigned i = 0; i < n; i++) {
    const ui_state_t before = *ui;
    controls_event(ui, (ui_event_t){.kind = events[i]});
    char name[64];
    snprintf(name, sizeof name, "%s, step %u", what, i);
    same_as_whole(&before, ui, name);
  }
}

static void repeat(ui_state_t *ui, ui_event_kind_t kind, unsigned n, const char *what) {
  for (unsigned i = 0; i < n; i++) walk(ui, &kind, 1, what);
}

static void menus_and_list(void) {
  ui_state_t ui;
  controls_init(&ui, &ops);
  repeat(&ui, UI_RIGHT, 8, "Home down");
  controls_event(&ui, (ui_event_t){.kind = UI_PRESS});  // Settings
  repeat(&ui, UI_RIGHT, 3, "Settings");
  repeat(&ui, UI_LEFT, 1, "Settings up");
  controls_event(&ui, (ui_event_t){.kind = UI_PRESS});  // the firmware update question
  repeat(&ui, UI_RIGHT, 2, "firmware update question");
  repeat(&ui, UI_LEFT, 2, "firmware update question back");
  controls_init(&ui, &ops);
  repeat(&ui, UI_RIGHT, 8, "Home down");
  repeat(&ui, UI_LEFT, 8, "Home up");
  controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});
  controls_event(&ui, (ui_event_t){.kind = UI_PRESS});  // the check's menu
  repeat(&ui, UI_RIGHT, 3, "check menu");
  controls_init(&ui, &ops);
  controls_event(&ui, (ui_event_t){.kind = UI_PRESS});  // Bands: the list
  repeat(&ui, UI_RIGHT, PRESET_COUNT + 2, "list down");   // scrolls past the screen
  repeat(&ui, UI_LEFT, PRESET_COUNT + 2, "list up");
}

// A band's detail, the calibration ranges and a calibration step (criterion 5).
static void band_and_calibration(void) {
  ui_state_t ui;
  controls_init(&ui, &ops);
  controls_event(&ui, (ui_event_t){.kind = UI_PRESS});  // Bands
  for (unsigned i = 0; i < 7; i++) controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});
  controls_event(&ui, (ui_event_t){.kind = UI_PRESS});  // 40m's detail
  repeat(&ui, UI_RIGHT, 6, "detail's buttons down");
  repeat(&ui, UI_LEFT, 6, "detail's buttons up");
  repeat(&ui, UI_RIGHT, 4, "detail to Calibrate");
  controls_event(&ui, (ui_event_t){.kind = UI_PRESS});  // the calibration ranges
  repeat(&ui, UI_RIGHT, 6, "ranges down");
  repeat(&ui, UI_LEFT, 6, "ranges up");
  controls_event(&ui, (ui_event_t){.kind = UI_PRESS});  // a step
  repeat(&ui, UI_RIGHT, 2, "step's buttons");
  repeat(&ui, UI_LEFT, 2, "step's buttons back");
  repeat(&ui, UI_PRESS, 3, "measuring: reads like, then the next step");
  for (int i = 0; i < 12 && ui.standard != STANDARD_THRU; i++) repeat(&ui, UI_PRESS, 1, "on to THRU");
  if (ui.standard != STANDARD_THRU) { failures++; printf("FAIL: the walk didn't reach THRU\n"); }
  repeat(&ui, UI_RIGHT, 3, "THRU's buttons");
  repeat(&ui, UI_LEFT, 3, "THRU's buttons back");
}

static void setups(void) {
  ui_state_t ui;
  static const ui_event_kind_t walk_setup[] = {UI_RIGHT, UI_RIGHT, UI_PRESS, UI_RIGHT, UI_LEFT, UI_PRESS,
                                               UI_LEFT, UI_RIGHT, UI_LEFT, UI_LEFT, UI_RIGHT, UI_RIGHT};
  for (unsigned which = 2; which <= 3; which++) {  // Test transformer, Cable check
    controls_init(&ui, &ops);
    for (unsigned i = 0; i < which; i++) controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});
    controls_event(&ui, (ui_event_t){.kind = UI_PRESS});
    walk(&ui, walk_setup, sizeof walk_setup / sizeof walk_setup[0], which == 2 ? "transformer setup" : "cable setup");
    repeat(&ui, UI_RIGHT, 12, "setup option round");
  }
  {  // Home's Chart: one setup (the chart's own switch gives Smith)
    controls_init(&ui, &ops);
    for (unsigned i = 0; i < 4; i++) controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});
    controls_event(&ui, (ui_event_t){.kind = UI_PRESS});
    repeat(&ui, UI_LEFT, 3, "Start down to the limit");
    repeat(&ui, UI_RIGHT, 12, "Start up");  // 600 Hz, 1, 2 ... MHz: across 15.205's 8.291-8.294 MHz
    walk(&ui, (const ui_event_kind_t[]){UI_PRESS}, 1, "on to Stop");
    ui.sweep.stop = 298000000;  // Stop across 300 MHz: the harmonics line comes and goes
    repeat(&ui, UI_RIGHT, 4, "Stop over 300 MHz");
    repeat(&ui, UI_LEFT, 4, "Stop back under");
    walk(&ui, (const ui_event_kind_t[]){UI_PRESS, UI_RIGHT, UI_RIGHT, UI_LEFT, UI_PRESS, UI_LEFT, UI_LEFT, UI_RIGHT, UI_LEFT, UI_LEFT},
         10, "Step, the buttons, back to Start");
    ui.sweep = (sweep_t){7000000, 7300000, 1};  // no notes at all, then some
    ui.focus = SWEEP_START;
    repeat(&ui, UI_LEFT, 80, "Start down from 40 m");
  }
}

// The chart's cursor alone moving: erased and drawn where it was and is, the trace left as it was.
static void chart_cursor(void) {
  for (unsigned band = 0; band < 2; band++) {
    for (unsigned smith = 0; smith < 2; smith++) {
      ui_state_t ui;
      controls_init(&ui, &ops);
      ui.screen = band ? SCREEN_CHART : SCREEN_SWEEP;
      ui.selected = 7;  // 40m
      ui.sweep = (sweep_t){7000000, 7300000, 1};
      ui.smith = smith;
      float g[TUNE_POINTS][2];
      for (unsigned i = 0; i < TUNE_POINTS; i++) {
        const float d = fabsf((float)i - 40.0f) / 120.0f;
        g[i][0] = d; g[i][1] = 0.3f * d - 0.1f;
      }
      controls_sweep(&ui, (const float (*)[2])g, TUNE_POINTS);
      static chart_view_t a, b;
      for (unsigned i = 0; i < 70; i++) {
        chart_view(&ui, &a);
        sim_clear();
        draw_chart_view(NULL, &a);
        controls_event(&ui, (ui_event_t){.kind = i < 40 ? UI_LEFT : UI_RIGHT});
        chart_view(&ui, &b);
        sim_reset_painted();
        draw_chart_view(&a, &b);
        const unsigned long changes = sim_changes();
        for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) kept[y][x] = sim_pixel(x, y);
        sim_clear();
        draw_chart_view(NULL, &a);
        unsigned long net = 0;  // pixels that really differ between the two frames
        for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) net += kept[y][x] != sim_pixel(x, y);
        sim_clear();
        draw_chart_view(NULL, &b);
        int bad = 0;
        for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) bad += kept[y][x] != sim_pixel(x, y);
        CHECK(!bad, "chart %u/%u cursor step %u: %d pixels differ from a whole redraw", band, smith, i, bad);
        // Changes past the net are pixels that went away and came back: a flash. The cursor's text lines
        // are erased and written again (their letters blink); the trace and grid must not be.
        CHECK(changes - net < FLASH_LIMIT, "chart %u/%u cursor step %u: %lu pixels flash", band, smith, i, changes - net);
        steps++;
      }
    }
  }
}

int main(void) {
  menus_and_list();
  band_and_calibration();
  setups();
  chart_cursor();
  if (failures) { printf("%d failed (%u steps)\n", failures, steps); return 1; }
  printf("redraw: all ok (%u steps)\n", steps);
  return 0;
}
