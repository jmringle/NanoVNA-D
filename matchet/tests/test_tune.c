/*
 * The charts' arithmetic in tune.c: points, the dip, trimming, the 2:1 span (Tune Mode's screen went
 * 2026-12-16; its tests of the screen moved to test_chart.c or were already there):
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

// The SWR zones (user 2026-12-19: green under 1.5, yellow to under 4, since at 3:1 most tuners still match,
// red from 4), judged on the SWR as shown, to 2 decimals, so "4.00" is never yellow and "1.50" never green.
static void the_zones(void) {
  CHECK(swr_zone(1.0f) == SWR_GOOD, "1.00 good");
  CHECK(swr_zone(1.49f) == SWR_GOOD, "1.49 good");
  CHECK(swr_zone(1.494f) == SWR_GOOD, "1.494 shows 1.49: good");
  CHECK(swr_zone(1.495f) == SWR_CLOSE, "1.495 shows 1.50: close");
  CHECK(swr_zone(1.5f) == SWR_CLOSE, "1.50 close");
  CHECK(swr_zone(3.0f) == SWR_CLOSE, "3.00 close (most tuners match it)");
  CHECK(swr_zone(3.99f) == SWR_CLOSE, "3.99 close");
  CHECK(swr_zone(3.996f) == SWR_HIGH, "3.996 shows 4.00: high");
  CHECK(swr_zone(4.0f) == SWR_HIGH, "4.00 high");
  CHECK(swr_zone(9.99f) == SWR_HIGH, "9.99 high");
  CHECK(swr_zone(TUNE_OFF_SCALE) == SWR_HIGH, "off the scale (nothing attached) high");
  CHECK(swr_zone(TUNE_NO_READING) == SWR_NONE, "no reading: no zone");
}

int main(void) {
  the_arithmetic();
  the_2_to_1_span();
  the_zones();
  printf("%s\n", failures ? "FAILED" : "ok: tune tests");
  return failures ? 1 : 0;
}
