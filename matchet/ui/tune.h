/* Tune Mode's arithmetic: where a sweep's points are, its lowest SWR, and which way that is from the band.
 * No drawing, no hardware. */
#ifndef MATCHET_TUNE_H
#define MATCHET_TUNE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum { DIP_BELOW, DIP_IN, DIP_ABOVE } dip_side_t;
typedef struct { bool found; unsigned index; float swr; } dip_t;

uint32_t tune_hz(uint32_t start, uint32_t stop, unsigned count, unsigned i);         // point i of a sweep
unsigned tune_nearest(uint32_t start, uint32_t stop, unsigned count, uint32_t hz);   // the point nearest hz
// The NanoVNA builds with -ffast-math: the compiler may assume no float is ever NaN or infinite and drop
// checks for them. So SWR never is: these two stand for no reading and off the scale, and readings from
// the NanoVNA are checked by their bits (tune_gamma_ok), which no compiler assumption can remove.
#define TUNE_NO_READING (-1.0f)
#define TUNE_OFF_SCALE 1.0e9f
bool tune_gamma_ok(const float gamma[2]);  // both parts finite: not NaN, not infinite

// The SWR graph's top: the smallest of 3, 5, 10 holding `high`, 10 at most (the band's highest SWR; no
// reading: keep the scale, or 10 before there is one). Up at once; down only under 80% of the next step down, so a reading on a boundary doesn't jump.
unsigned tune_scale(unsigned now, float high);
float tune_swr(const float gamma[2]);  // TUNE_OFF_SCALE for |gamma| 1 or more; TUNE_NO_READING for a bad one
dip_t tune_dip(const float (*gamma)[2], unsigned count);  // the lowest SWR that's a reading (no reading: skipped)
// About how much to trim, in tenths of a percent of the antenna's length, to move a dip at dip_hz to the
// band's middle: resonance goes up as an antenna gets shorter, roughly in proportion. At least 1 (0.1%).
unsigned tune_trim_tenths(uint32_t dip_hz, uint32_t low, uint32_t high);
// The same in inches, tenths of: per full-size quarter-wave element (about 234 / f(MHz) ft long, its
// resonance in proportion), 2808 x |1/middle - 1/dip| with MHz. At least 1 (0.1 in).
unsigned tune_trim_inch_tenths(uint32_t dip_hz, uint32_t low, uint32_t high);
// "16.7 in", or "10.6 ft" from 100 in up.
void format_length(char *out, size_t size, unsigned inch_tenths);
// What the SWR graph spans: the band, or the whole sweep when the band is one frequency (ADS-B).
void tune_graph_range(uint32_t start, uint32_t stop, uint32_t low, uint32_t high, uint32_t *from, uint32_t *to);
dip_side_t tune_side(uint32_t hz, uint32_t low, uint32_t high);                      // edges are in the band
bool format_swr(char *out, size_t size, float swr);  // "1.35", ">10"; false and "" if it isn't a reading
// Good, close or high (user 2026-12-19): under 1.5, under 4 (at 3:1 most tuners still match), 4 and over, on
// the SWR as format_swr shows it, so the color never disagrees with the number. Off the scale: high.
typedef enum { SWR_NONE, SWR_GOOD, SWR_CLOSE, SWR_HIGH } swr_zone_t;
swr_zone_t swr_zone(float swr);
// The 2:1 span: around the best SWR, the points at 2.0 or less, and past them where a straight line to the
// next point crosses 2.0. A sweep end or a point that isn't a reading ends it there: open (it's at least that).
typedef struct { bool found; uint32_t low, high; bool low_open, high_open; } span_t;
span_t tune_span(const float (*gamma)[2], unsigned count, uint32_t start, uint32_t stop);
// "2:1 150 kHz", "2:1 300+ kHz" (open), "2:1 1.250 MHz", "2:1 under 1 kHz"; "2:1 whole band" when it
// covers band_low..band_high (band_high 0: no band); "" with no span. At least 16 bytes.
void format_span(char *out, size_t size, const span_t *span, uint32_t band_low, uint32_t band_high);

#endif
