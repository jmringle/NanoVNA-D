/*
 * Antenna Check (Radio repo, matchet/docs/plans/handheld-ui.md, Antenna Check criteria 1-8):
 *   make -C matchet check-test
 * Each band of a set is swept in turn; sweeps come in through controls_sweep as S11 (gamma).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/check.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/tune.h"
#include "../ui/ui.h"
#include "../tables.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static char swept[48];
static unsigned sweeps_asked;
static void fake_sweep(uint32_t start, uint32_t stop) {
  snprintf(swept, sizeof swept, "%u-%u", (unsigned)start, (unsigned)stop);
  sweeps_asked++;
}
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

static char range_of(const char *name, char *out, size_t size) {
  const preset_t *p = &presets[preset_index(name)];
  snprintf(out, size, "%u-%u", (unsigned)p->start, (unsigned)p->stop);
  return 0;
}

// The preset list, then up from the first preset to a check row, and press.
static ui_state_t checking(unsigned set) {
  ui_state_t ui;
  swept[0] = 0;
  sweeps_asked = 0;
  controls_init(&ui, &ops);
  controls_event(&ui, jog(UI_LEFT));                       // 160m -> Check VHF/UHF
  if (set == CHECK_HF) controls_event(&ui, jog(UI_LEFT));  // -> Check HF bands
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

// A sweep of the band under way: SWR `in` inside the band, `out` outside it (its margins).
static void sweep_band(ui_state_t *ui, float in, float out) {
  uint32_t start, stop;
  CHECK(controls_sweep_range(ui, &start, &stop), "a range is being swept");
  const preset_t *p = NULL;
  for (unsigned i = 0; i < PRESET_COUNT; i++)
    if (presets[i].start == start && presets[i].stop == stop) p = &presets[i];
  static float g[101][2];
  for (unsigned i = 0; i < 101; i++) {
    const uint32_t hz = tune_hz(start, stop, 101, i);
    const float s = p && hz >= p->low && hz <= p->high ? in : out;
    g[i][0] = isinf(s) ? 1.0f : isnan(s) ? NAN : (s - 1.0f) / (s + 1.0f);
    g[i][1] = isnan(s) ? NAN : 0.0f;
  }
  controls_sweep(ui, (const float (*)[2])g, 101);
}

static void the_sets(void) {
  static const char *const hf[] = {"160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m"};
  static const char *const vhf[] = {"6m", "2m", "1.25m", "70cm"};
  unsigned at[CHECK_BANDS_MAX];
  CHECK(check_set(CHECK_HF, at) == 10, "HF: 10 bands");
  for (unsigned i = 0; i < 10; i++) CHECK(at[i] == preset_index(hf[i]), "HF band %u: %s", i, hf[i]);
  CHECK(check_set(CHECK_VHF, at) == 4, "VHF/UHF: 4 bands");
  for (unsigned i = 0; i < 4; i++) CHECK(at[i] == preset_index(vhf[i]), "VHF/UHF band %u: %s", i, vhf[i]);
  CHECK(check_set(0, at) == 0 && check_set(3, at) == 0, "no other sets");
}

static void the_list_has_two_check_rows_above_the_presets(void) {
  ui_state_t ui;
  controls_init(&ui, &ops);
  CHECK(shown(&ui, "Check HF bands") != NULL && shown(&ui, "Check VHF/UHF") != NULL, "both rows at the top");
  const sim_text_t *hf = shown(&ui, "Check HF bands"), *first = shown(&ui, "160m");
  CHECK(hf && first && hf->y < first->y, "above the presets");
  CHECK(sim_pixel(2, first->y + 1) == COLOR_SELECTED, "the first preset starts highlighted");
  controls_event(&ui, jog(UI_LEFT));
  const sim_text_t *vhf = shown(&ui, "Check VHF/UHF");
  CHECK(vhf && sim_pixel(2, vhf->y + 1) == COLOR_SELECTED, "up: Check VHF/UHF");
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));  // past the top: stays
  hf = shown(&ui, "Check HF bands");
  CHECK(hf && sim_pixel(2, hf->y + 1) == COLOR_SELECTED, "up again: Check HF bands, the top");
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_PRESET_DETAIL && ui.selected == preset_index("160m"), "down twice and press: 160m");
  controls_init(&ui, &ops);
  vhf = shown(&ui, "Check VHF/UHF");
  if (vhf) controls_event(&ui, tap(vhf));
  CHECK(ui.screen == SCREEN_CHECK, "a tap opens the check");
  controls_init(&ui, &ops);
  for (unsigned i = 0; i < PRESET_COUNT + 5; i++) controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.selected == PRESET_COUNT - 1 && shown(&ui, presets[PRESET_COUNT - 1].name) != NULL, "the last preset still scrolls into view");
}

static void it_sweeps_each_band_in_turn(void) {
  char want[48];
  ui_state_t ui = checking(CHECK_HF);
  range_of("160m", want, sizeof want);
  CHECK(ui.screen == SCREEN_CHECK && strcmp(swept, want) == 0, "160m first: %s", swept);
  CHECK(shown(&ui, "Check HF bands") != NULL, "the title");
  CHECK(shown(&ui, "Sweeping") != NULL, "160m sweeping");
  CHECK(shown(&ui, "...") != NULL, "the rest waiting");
  controls_sweep(&ui, NULL, 0);  // a sweep that didn't finish
  float g[1][2] = {{0, 0}};
  controls_sweep(&ui, (const float (*)[2])g, 1);
  CHECK(sweeps_asked == 1, "an unfinished sweep doesn't move on");
  sweep_band(&ui, 1.2f, 3.0f);
  range_of("80m", want, sizeof want);
  CHECK(strcmp(swept, want) == 0, "then 80m: %s", swept);
  CHECK(shown(&ui, "1.20") != NULL, "160m's verdict: the band's best SWR");
  for (int b = 1; b < 10; b++) sweep_band(&ui, 1.2f, 3.0f);
  CHECK(sweeps_asked == 10, "one sweep asked per band: %u", sweeps_asked);
  sweep_band(&ui, 1.2f, 3.0f);
  CHECK(sweeps_asked == 10, "after the last, nothing more asked");
  CHECK(shown(&ui, "Sweeping") == NULL && shown(&ui, "...") == NULL, "all done");
}

static unsigned color_in(const sim_text_t *t, color_t c) {
  unsigned n = 0;
  for (int y = t->y; y < t->y + t->h; y++) for (int x = t->x; x < t->x + t->w; x++) n += sim_pixel(x, y) == c;
  return n;
}

// The verdicts: the band's best SWR in its zone's color, and where the dip is when it's outside.
static void the_verdicts(void) {
  ui_state_t ui = checking(CHECK_VHF);
  sweep_band(&ui, 1.3f, 2.0f);           // 6m: good in the band
  sweep_band(&ui, 2.5f, 1.2f);           // 2m: OK in the band, but better outside: the dip is out there
  sweep_band(&ui, INFINITY, INFINITY);   // 1.25m: nothing attached
  sweep_band(&ui, NAN, NAN);             // 70cm: no reading at all
  const sim_text_t *t = shown(&ui, "1.30");
  CHECK(t && color_in(t, COLOR_GOOD) > 0, "6m: 1.30, green");
  t = shown(&ui, "2.50");
  CHECK(t && color_in(t, COLOR_OK) > 0, "2m: 2.50, yellow");
  CHECK(shown(&ui, "dip below") != NULL, "2m: the dip is outside the band, below (the margins are 1.2 both sides; the first lowest is below)");
  t = shown(&ui, ">10");
  CHECK(t && color_in(t, COLOR_POOR) > 0, "1.25m: >10, red");
  CHECK(shown(&ui, "No reading") != NULL, "70cm: no reading");
  ui = checking(CHECK_VHF);
  float g[101][2];
  uint32_t start, stop;
  controls_sweep_range(&ui, &start, &stop);
  const preset_t *p = &presets[preset_index("6m")];
  for (unsigned i = 0; i < 101; i++) {  // 6m: 2.0 in the band, 1.1 only above it
    const uint32_t hz = tune_hz(start, stop, 101, i);
    const float s = hz > p->high ? 1.1f : 2.0f;
    g[i][0] = (s - 1) / (s + 1);
    g[i][1] = 0;
  }
  controls_sweep(&ui, (const float (*)[2])g, 101);
  CHECK(shown(&ui, "dip above") != NULL && shown(&ui, "2.00") != NULL, "6m: 2.00 in the band, dip above");
  // Good in the band (under 1.5): no dip note, though a point outside reads lower (found in the simulator: a
  // flat 1.20 said "dip below").
  ui = checking(CHECK_VHF);
  sweep_band(&ui, 1.3f, 1.2f);
  CHECK(shown(&ui, "1.30") != NULL && shown(&ui, "dip below") == NULL, "6m: 1.30 is good: no dip note");
  ui = checking(CHECK_VHF);
  sweep_band(&ui, 1.5f, 1.2f);
  CHECK(shown(&ui, "1.50") != NULL && shown(&ui, "dip below") != NULL, "6m: 1.50 is OK, not good: the note");
}

// After: the jog over the rows and the buttons (Back first); a row opens its band's Chart; Again reruns.
static void after_the_check(void) {
  char want[48];
  ui_state_t ui = checking(CHECK_VHF);
  for (int b = 0; b < 4; b++) sweep_band(&ui, 1.2f, 3.0f);
  CHECK(ui.focus == CHECK_FOCUS_BACK(4), "Back focused");
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_PRESS));  // Again
  range_of("6m", want, sizeof want);
  CHECK(ui.screen == SCREEN_CHECK && strcmp(swept, want) == 0 && shown(&ui, "Sweeping") != NULL, "Again: 6m first again");
  for (int b = 0; b < 4; b++) sweep_band(&ui, 1.2f, 3.0f);
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_LEFT));   // Back -> 70cm -> 1.25m -> 2m
  controls_event(&ui, jog(UI_PRESS));
  range_of("2m", want, sizeof want);
  CHECK(ui.screen == SCREEN_CHART && ui.selected == preset_index("2m") && strcmp(swept, want) == 0, "a row: its band's Chart");
  ui = checking(CHECK_VHF);
  for (int b = 0; b < 4; b++) sweep_band(&ui, 1.2f, 3.0f);
  const sim_text_t *row = shown(&ui, "70cm");
  if (row) controls_event(&ui, tap(row));
  CHECK(ui.screen == SCREEN_CHART && ui.selected == preset_index("70cm"), "a tap on a row too");
  ui = checking(CHECK_VHF);
  const sim_text_t *back = shown(&ui, "Back");
  if (back) controls_event(&ui, tap(back));
  CHECK(ui.screen == SCREEN_PRESETS, "Back, even while sweeping: the list");
  const sim_text_t *vhf = shown(&ui, "Check VHF/UHF");
  CHECK(vhf && sim_pixel(2, vhf->y + 1) == COLOR_SELECTED, "on the check's row");
  ui = checking(CHECK_VHF);
  controls_event(&ui, jog(UI_LEFT));  // while sweeping: rows not done can't open
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CHECK, "70cm not swept yet: stays");
}

static color_t pixels[SCREEN_H][SCREEN_W];
static void keep_pixels(void) { for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) pixels[y][x] = sim_pixel(x, y); }
static unsigned pixels_changed(void) {
  unsigned n = 0;
  for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) n += pixels[y][x] != sim_pixel(x, y);
  return n;
}

// Only the rows that changed redraw, and the result is exactly a full redraw.
static void updates_end_up_as_a_full_redraw(void) {
  static check_view_t on_lcd;
  ui_state_t ui = checking(CHECK_HF);
  sim_clear();
  draw_check_update(&ui, &on_lcd, false);
  keep_pixels();
  sim_clear_texts();
  draw_check_update(&ui, &on_lcd, true);
  CHECK(pixels_changed() == 0 && sim_text_count() == 0, "nothing new: nothing drawn");
  for (int step = 0; step < 14; step++) {
    if (step < 10) sweep_band(&ui, step % 2 ? 1.2f : 4.0f, 2.0f);
    else controls_event(&ui, jog(step < 13 ? UI_LEFT : UI_RIGHT));
    sim_clear_texts();
    draw_check_update(&ui, &on_lcd, true);
    CHECK(sim_text_count() <= 8, "step %d: a few lines redrawn, not the screen: %u", step, sim_text_count());
    keep_pixels();
    sim_clear();
    draw_check(&ui);
    CHECK(pixels_changed() == 0, "step %d: the update matches a full redraw (%u pixels differ)", step, pixels_changed());
    sim_clear();  // the next update draws over the full redraw: the same pixels
    draw_check(&ui);
  }
}

int main(void) {
  the_sets();
  the_list_has_two_check_rows_above_the_presets();
  it_sweeps_each_band_in_turn();
  the_verdicts();
  after_the_check();
  updates_end_up_as_a_full_redraw();
  if (failures) { printf("FAILED\n"); return 1; }
  printf("ok: check tests\n");
  return 0;
}
