/*
 * Tune Mode (Radio repo, matchet/docs/plans/handheld-ui.md, Tune Mode criteria 1-7):
 *   make -C matchet tune-test
 * Sweeps come in through controls_sweep, as the NanoVNA sends them after each one finishes.
 * Worked example: 40m sweeps 6785500-7514500 Hz in 101 points, 7290 Hz apart; point 50 is 7.15 MHz.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/tune.h"
#include "../ui/ui.h"
#include "../tables.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static char tuned[48];
static void fake_tune(uint32_t start, uint32_t stop) { snprintf(tuned, sizeof tuned, "%u-%u", (unsigned)start, (unsigned)stop); }
static const nanovna_ops_t ops = {.tune = fake_tune};

static ui_event_t jog(ui_event_kind_t kind) { return (ui_event_t){.kind = kind}; }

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

static ui_state_t tuning(const char *preset) {
  ui_state_t ui;
  tuned[0] = 0;
  controls_init(&ui, &ops);
  controls_event(&ui, jog(UI_PRESS));  // Home: Bands
  ui.selected = preset_index(preset);
  controls_event(&ui, jog(UI_PRESS));  // open the preset
  controls_event(&ui, jog(UI_RIGHT));  // Back -> Tune
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

// The NanoVNA sends S11 (gamma); the tests write SWR, easier to read, and turn it into gamma on the real
// axis: (s - 1) / (s + 1). Infinite SWR is gamma 1 (nothing attached); not a number stays not a number.
static const float (*as_gamma(const float *swr, unsigned n))[2] {
  static float g[101][2];
  for (unsigned i = 0; i < n && i < 101; i++) {
    g[i][0] = isinf(swr[i]) ? 1.0f : (swr[i] - 1.0f) / (swr[i] + 1.0f);
    g[i][1] = swr[i] == swr[i] ? 0.0f : NAN;
  }
  return (const float (*)[2])g;
}

// 101 points, lowest (1.2) at `dip`, rising by 0.05 a point away from it.
static void v_shape(float *swr, unsigned dip) {
  for (unsigned i = 0; i < 101; i++) swr[i] = 1.2f + 0.05f * (float)(i > dip ? i - dip : dip - i);
}

static void the_arithmetic(void) {
  CHECK(tune_hz(6785500, 7514500, 101, 50) == 7150000, "point 50 of 40m: %u", (unsigned)tune_hz(6785500, 7514500, 101, 50));
  CHECK(tune_hz(6785500, 7514500, 101, 100) == 7514500 && tune_hz(6785500, 7514500, 101, 0) == 6785500, "the ends");
  CHECK(tune_hz(1000000000, 4000000000u, 101, 100) == 4000000000u, "no overflow near the top of uint32");
  CHECK(tune_nearest(6785500, 7514500, 101, 7150000) == 50, "nearest to 7.15 MHz: 50");
  CHECK(tune_nearest(6785500, 7514500, 101, 1) == 0 && tune_nearest(6785500, 7514500, 101, 9000000) == 100, "clamped");
  CHECK(tune_side(6999999, 7000000, 7300000) == DIP_BELOW, "below");
  CHECK(tune_side(7000000, 7000000, 7300000) == DIP_IN && tune_side(7300000, 7000000, 7300000) == DIP_IN, "edges are in");
  CHECK(tune_side(7300001, 7000000, 7300000) == DIP_ABOVE, "above");

  float swr[101];
  v_shape(swr, 37);
  dip_t d = tune_dip(as_gamma(swr, 101), 101);
  CHECK(d.found && d.index == 37 && fabsf(d.swr - 1.2f) < 1e-6f, "the lowest point: %u", d.index);
  swr[37] = NAN;
  d = tune_dip(as_gamma(swr, 101), 101);
  CHECK(d.found && (d.index == 36 || d.index == 38), "a point that isn't a number is skipped");
  for (unsigned i = 0; i < 101; i++) swr[i] = NAN;
  CHECK(!tune_dip(as_gamma(swr, 101), 101).found, "no reading at all");
  for (unsigned i = 0; i < 101; i++) swr[i] = INFINITY;
  d = tune_dip(as_gamma(swr, 101), 101);
  CHECK(d.found && d.swr == TUNE_OFF_SCALE, "all off the scale: found, off the scale");

  // SWR from gamma, worked by hand: SWR = (1 + |g|) / (1 - |g|).
  struct { float re, im, swr; } g[] = {
    {0, 0, 1},
    {1.0f / 3, 0, 2},
    {-1.0f / 3, 0, 2},
    {0, 0.5f, 3},
    {0, -0.5f, 3},
    {1, 0, TUNE_OFF_SCALE},           // nothing attached
    {0.8f, 0.8f, TUNE_OFF_SCALE},     // |gamma| over 1: a bad calibration
    {NAN, 0, TUNE_NO_READING},        // bad readings from the NanoVNA
    {0, INFINITY, TUNE_NO_READING},
    {-INFINITY, 0, TUNE_NO_READING},
  };
  for (unsigned i = 0; i < sizeof g / sizeof g[0]; i++) {
    const float gamma[2] = {g[i].re, g[i].im};
    float s = tune_swr(gamma);
    bool swr_ok = g[i].swr < 1 || g[i].swr == TUNE_OFF_SCALE ? s == g[i].swr : fabsf(s - g[i].swr) < 1e-4f;
    CHECK(swr_ok, "gamma %g%+gj: SWR %g, want %g", (double)g[i].re, (double)g[i].im, (double)s, (double)g[i].swr);
  }

  struct { float swr; const char *want; bool ok; } f[] = {
    {1.0f, "1.00", true}, {1.346f, "1.35", true}, {9.99f, "9.99", true},
    {9.996f, ">10", true}, {25.0f, ">10", true}, {TUNE_OFF_SCALE, ">10", true},
    {TUNE_NO_READING, "", false}, {0.5f, "", false}, {-3.0f, "", false},
  };
  for (unsigned i = 0; i < sizeof f / sizeof f[0]; i++) {
    char out[8];
    bool ok = format_swr(out, sizeof out, f[i].swr);
    CHECK(ok == f[i].ok && strcmp(out, f[i].want) == 0, "SWR %g: \"%s\" %d, want \"%s\" %d", (double)f[i].swr, out, ok, f[i].want, f[i].ok);
  }
}

static void tune_opens_from_a_preset_and_sweeps_its_range(void) {
  ui_state_t ui = tuning("40m");
  CHECK(ui.screen == SCREEN_TUNE, "Tune opens Tune Mode");
  CHECK(shown(&ui, "40m Tune") != NULL, "titled with the band and the screen, no colon (UI review 2026-12-15)");
  CHECK(strcmp(tuned, "6785500-7514500") == 0, "sweeps 40m's range: %s", tuned);
  CHECK(shown(&ui, "Sweeping...") != NULL, "says it's sweeping until the first sweep");
  char why[160];
  CHECK(sim_check(why, sizeof why), "fits: %s", why);
}

static void the_dip_is_big_with_which_way_to_trim(void) {
  float swr[101];
  struct { unsigned dip; const char *at, *side; } cases[] = {
    {0, "at 6.786 MHz", "Below the band: shorten"},   // 6.7855 < 7.0: resonant low, antenna long
    {50, "at 7.15 MHz", "In the band"},
    {100, "at 7.515 MHz", "Above the band: lengthen"},
  };
  for (unsigned c = 0; c < 3; c++) {
    ui_state_t ui = tuning("40m");
    v_shape(swr, cases[c].dip);
    controls_sweep(&ui, as_gamma(swr, 101), 101);
    const sim_text_t *big = shown(&ui, "1.20");
    CHECK(big && big->h == font_big.height, "dip %u: 1.20 in the big font", cases[c].dip);
    CHECK(shown(&ui, cases[c].at) != NULL, "dip %u: %s", cases[c].dip, cases[c].at);
    CHECK(shown(&ui, cases[c].side) != NULL, "dip %u: %s", cases[c].dip, cases[c].side);
    char why[160];
    CHECK(sim_check(why, sizeof why), "dip %u fits: %s", cases[c].dip, why);
  }
}

static void the_cursor_starts_mid_band_and_moves_a_point_at_a_time(void) {
  float swr[101];
  ui_state_t ui = tuning("40m");
  v_shape(swr, 0);  // point 50: 1.2 + 50 * 0.05 = 3.7
  controls_sweep(&ui, as_gamma(swr, 101), 101);
  CHECK(shown(&ui, "Cursor 7.15 MHz: SWR 3.70") != NULL, "the band's middle, 7.15 MHz, labeled as the cursor");
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(shown(&ui, "Cursor 7.157 MHz: SWR 3.75") != NULL, "one point up: 7.15729 MHz, to the kHz");
  for (int i = 0; i < 200; i++) controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.tune.cursor == 100 && shown(&ui, "Cursor 7.515 MHz: SWR 6.20") != NULL, "stops at the top");
  for (int i = 0; i < 200; i++) controls_event(&ui, jog(UI_LEFT));
  CHECK(ui.tune.cursor == 0 && shown(&ui, "Cursor 6.786 MHz: SWR 1.20") != NULL, "stops at the bottom");
  CHECK(ui.screen == SCREEN_TUNE, "moving doesn't leave");
}

// UI review 2026-12-15: the labeled cursor line fits on every preset, at its widest: the top point (the
// longest frequency) with no reading there.
static void the_cursor_line_fits_on_every_preset(void) {
  float swr[101];
  for (unsigned i = 0; i < 101; i++) swr[i] = 1.5f;
  swr[100] = NAN;
  for (unsigned p = 0; p < PRESET_COUNT; p++) {
    ui_state_t ui = tuning(presets[p].name);
    controls_sweep(&ui, as_gamma(swr, 101), 101);
    for (int i = 0; i < 200; i++) controls_event(&ui, jog(UI_RIGHT));
    sim_clear();
    controls_draw(&ui);
    bool cursor = false;  // a line "Cursor <top> MHz: no reading"
    for (unsigned i = 0; i < sim_text_count(); i++)
      cursor |= strncmp(sim_texts()[i].text, "Cursor ", 7) == 0 && strstr(sim_texts()[i].text, ": no reading");
    char why[160];
    CHECK(cursor && sim_check(why, sizeof why), "%s: the cursor line fits (%s)", presets[p].name, why);
  }
}

static void bad_readings_never_show_a_wrong_number(void) {
  float swr[101];
  ui_state_t ui = tuning("40m");
  for (unsigned i = 0; i < 101; i++) swr[i] = NAN;
  controls_sweep(&ui, as_gamma(swr, 101), 101);
  CHECK(shown(&ui, "No reading") != NULL, "nothing readable: says so");
  for (unsigned i = 0; i < 101; i++) swr[i] = INFINITY;  // nothing attached: |gamma| 1
  controls_sweep(&ui, as_gamma(swr, 101), 101);
  const sim_text_t *big = shown(&ui, ">10");
  CHECK(big && big->h == font_big.height, "off the scale: >10, big");
  CHECK(shown(&ui, "SWR above 10") != NULL, "and in words");
  CHECK(shown(&ui, "Below the band: shorten") == NULL && shown(&ui, "at 6.786 MHz") == NULL,
        "no dip to trim to: no frequency, no advice");
  CHECK(shown(&ui, "Is the antenna attached?") != NULL, "a hint instead");
  v_shape(swr, 50);
  controls_sweep(&ui, as_gamma(swr, 101), 101);
  controls_sweep(&ui, NULL, 0);  // a sweep that didn't finish
  controls_sweep(&ui, as_gamma(swr, 1), 1);
  CHECK(shown(&ui, "1.20") != NULL && shown(&ui, "In the band") != NULL, "the last good sweep stays");
}

static void a_restricted_band_gets_one_line(void) {
  ui_state_t ui = tuning("Airband");  // 93.5-151.5 MHz takes in 108-121.94 MHz
  CHECK(shown(&ui, "Restricted band: keep it brief") != NULL, "Airband: the notice");
  char why[160];
  CHECK(sim_check(why, sizeof why), "fits: %s", why);
  ui = tuning("40m");
  CHECK(shown(&ui, "Restricted band: keep it brief") == NULL, "40m: no notice");
}

static void press_or_back_leaves_and_other_sweeps_are_ignored(void) {
  ui_state_t ui = tuning("40m");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_PRESET_DETAIL, "press leaves");
  float swr[101];
  v_shape(swr, 50);
  controls_sweep(&ui, as_gamma(swr, 101), 101);
  CHECK(ui.screen == SCREEN_PRESET_DETAIL && ui.tune.count == 0, "a sweep outside Tune Mode changes nothing");
  ui = tuning("40m");
  const sim_text_t *back = shown(&ui, "Back");
  if (back) controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = back->x + 2, .y = back->y + 2});
  CHECK(ui.screen == SCREEN_PRESET_DETAIL, "a tap on Back leaves");
  ui_state_t plain;
  controls_init(&plain, NULL);
  controls_event(&plain, jog(UI_PRESS));  // Home: Bands
  controls_event(&plain, jog(UI_PRESS));
  CHECK(shown(&plain, "Tune") == NULL, "no NanoVNA functions: no Tune button");
}

static color_t pixels[SCREEN_H][SCREEN_W];
static void keep_pixels(void) { for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) pixels[y][x] = sim_pixel(x, y); }
static unsigned pixels_changed(void) {
  unsigned n = 0;
  for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < SCREEN_W; x++) n += pixels[y][x] != sim_pixel(x, y);
  return n;
}

// Updating draws only what changed (no flashing on the NanoVNA), and ends up exactly as a full redraw.
static void updates_redraw_only_what_changed(void) {
  static tune_view_t before, now;
  ui_state_t ui = tuning("40m");
  sim_clear();
  tune_view(ui.selected, &ui.tune, &before);
  draw_tune_view(NULL, &before);
  keep_pixels();
  unsigned texts = sim_text_count();
  draw_tune_view(&before, &before);
  CHECK(pixels_changed() == 0 && sim_text_count() == texts, "the same readings again: nothing drawn");

  float swr[101];
  // Sweeping -> a dip; cursor moves; no reading (lines go away); off the scale; back to a dip.
  for (int step = 0; step < 6; step++) {
    if (step == 0) { v_shape(swr, 50); controls_sweep(&ui, as_gamma(swr, 101), 101); }
    if (step == 1) controls_event(&ui, jog(UI_RIGHT));
    if (step == 2) { v_shape(swr, 10); controls_sweep(&ui, as_gamma(swr, 101), 101); }
    if (step == 3) { for (int i = 0; i < 101; i++) swr[i] = NAN; controls_sweep(&ui, as_gamma(swr, 101), 101); }
    if (step == 4) { for (int i = 0; i < 101; i++) swr[i] = INFINITY; controls_sweep(&ui, as_gamma(swr, 101), 101); }
    if (step == 5) { v_shape(swr, 90); controls_sweep(&ui, as_gamma(swr, 101), 101); }
    tune_view(ui.selected, &ui.tune, &now);
    draw_tune_view(&before, &now);
    keep_pixels();
    sim_clear();
    draw_tune_view(NULL, &now);
    CHECK(pixels_changed() == 0, "step %d: the update matches a full redraw (%u pixels differ)", step, pixels_changed());
    before = now;
  }
  sim_clear();
  draw_tune_view(NULL, &before);
  keep_pixels();
  controls_event(&ui, jog(UI_RIGHT));
  tune_view(ui.selected, &ui.tune, &now);
  draw_tune_view(&before, &now);
  unsigned changed = pixels_changed();
  CHECK(changed > 0 && changed < SCREEN_W * font_body.height, "a cursor move redraws one line, not the screen: %u", changed);
}

static void the_update_call_matches_a_full_redraw(void) {
  static tune_view_t on_lcd;
  float swr[101];
  ui_state_t ui = tuning("2m");
  v_shape(swr, 50);
  controls_sweep(&ui, as_gamma(swr, 101), 101);
  sim_clear();
  draw_tune_update(ui.selected, &ui.tune, &on_lcd, false);
  v_shape(swr, 20);
  controls_sweep(&ui, as_gamma(swr, 101), 101);
  draw_tune_update(ui.selected, &ui.tune, &on_lcd, true);
  keep_pixels();
  sim_clear();
  draw_tune(ui.selected, &ui.tune);
  CHECK(pixels_changed() == 0, "draw_tune_update ends as draw_tune (%u pixels differ)", pixels_changed());
}

// 2:1 bandwidth (2:1 criteria 1, 3, 5). Worked by hand: 11 points over 7.0-7.3 MHz, 30 kHz apart. SWR
// 1.0 at point 5, up 0.4 a point: 1.8 at 3 and 7, 2.2 at 2 and 8. A straight line from 1.8 to 2.2 crosses
// 2.0 halfway: 7.090 - 0.015 = 7.075 MHz and 7.210 + 0.015 = 7.225 MHz, 150 kHz wide.
static float span_g[11][2];
static void span_swr(unsigned i, float swr) { span_g[i][0] = (swr - 1.0f) / (swr + 1.0f); span_g[i][1] = 0.0f; }
static span_t span_of(void) { return tune_span((const float (*)[2])span_g, 11, 7000000, 7300000); }
static bool near_hz(uint32_t got, uint32_t want) { return got + 50 >= want && got <= want + 50; }

static void the_2_to_1_span(void) {
  char s[32];
  for (unsigned i = 0; i < 11; i++) span_swr(i, 1.0f + 0.4f * (float)(i > 5 ? i - 5 : 5 - i));
  span_t sp = span_of();
  CHECK(sp.found && near_hz(sp.low, 7075000) && near_hz(sp.high, 7225000) && !sp.low_open && !sp.high_open,
        "the V: 7.075-7.225 MHz (got %u-%u)", (unsigned)sp.low, (unsigned)sp.high);
  format_span(s, sizeof s, &sp, 0, 0);
  CHECK(strcmp(s, "2:1 150 kHz") == 0, "\"2:1 150 kHz\" (got %s)", s);
  format_span(s, sizeof s, &sp, 7100000, 7200000);
  CHECK(strcmp(s, "2:1 whole band") == 0, "it covers 7.1-7.2: whole band (got %s)", s);
  format_span(s, sizeof s, &sp, 7000000, 7300000);
  CHECK(strcmp(s, "2:1 150 kHz") == 0, "it doesn't cover 7.0-7.3 (got %s)", s);
  for (unsigned i = 0; i < 11; i++) span_swr(i, 1.5f);
  sp = span_of();
  CHECK(sp.found && sp.low == 7000000 && sp.high == 7300000 && sp.low_open && sp.high_open, "flat 1.5: the whole sweep, both open");
  format_span(s, sizeof s, &sp, 0, 0);
  CHECK(strcmp(s, "2:1 300+ kHz") == 0, "at least: \"2:1 300+ kHz\" (got %s)", s);
  for (unsigned i = 0; i < 11; i++) span_swr(i, 3.0f);
  CHECK(!span_of().found, "over 2 everywhere: none");
  format_span(s, sizeof s, &(span_t){0}, 0, 0);
  CHECK(s[0] == 0, "none: no words");
  for (unsigned i = 0; i < 11; i++) span_swr(i, 1.0f + 0.4f * (float)(i > 5 ? i - 5 : 5 - i));
  span_g[4][0] = NAN;
  sp = span_of();
  CHECK(sp.found && sp.low == 7150000 && sp.low_open && near_hz(sp.high, 7225000) && !sp.high_open,
        "a bad point at 4 ends the span at 5, open (got %u-%u)", (unsigned)sp.low, (unsigned)sp.high);
  for (unsigned i = 0; i < 11; i++) span_swr(i, 1.0f + 0.4f * (float)i);  // best at the start
  sp = span_of();
  CHECK(sp.found && sp.low == 7000000 && sp.low_open && near_hz(sp.high, 7075000), "at the sweep's start: open there");
  span_g[3][0] = 1.0f;  // off the scale past the span: the crossing is at the last point under 2
  sp = span_of();
  CHECK(sp.found && near_hz(sp.high, 7060000) && !sp.high_open, "off the scale next: ends at 7.060 (got %u)", (unsigned)sp.high);
  for (unsigned i = 0; i < 11; i++) { span_g[i][0] = NAN; span_g[i][1] = 0.0f; }
  CHECK(!span_of().found, "no reading: none");
  sp = (span_t){true, 7000000, 8250000, false, false};
  format_span(s, sizeof s, &sp, 0, 0);
  CHECK(strcmp(s, "2:1 1.250 MHz") == 0, "1 MHz and over in MHz (got %s)", s);
  sp = (span_t){true, 1240000000, 1240000400, false, false};
  format_span(s, sizeof s, &sp, 0, 0);
  CHECK(strcmp(s, "2:1 under 1 kHz") == 0, "under 1 kHz (got %s)", s);
}

int main(void) {
  the_arithmetic();
  the_2_to_1_span();
  tune_opens_from_a_preset_and_sweeps_its_range();
  the_dip_is_big_with_which_way_to_trim();
  the_cursor_starts_mid_band_and_moves_a_point_at_a_time();
  the_cursor_line_fits_on_every_preset();
  bad_readings_never_show_a_wrong_number();
  a_restricted_band_gets_one_line();
  press_or_back_leaves_and_other_sweeps_are_ignored();
  updates_redraw_only_what_changed();
  the_update_call_matches_a_full_redraw();
  printf("%s\n", failures ? "FAILED" : "ok: tune tests");
  return failures ? 1 : 0;
}
