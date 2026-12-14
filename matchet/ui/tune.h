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
dip_t tune_dip(const float *swr, unsigned count);  // the lowest SWR that's a reading (not a number: skipped)
dip_side_t tune_side(uint32_t hz, uint32_t low, uint32_t high);                      // edges are in the band
bool format_swr(char *out, size_t size, float swr);  // "1.35", ">10"; false and "" if it isn't a reading

#endif
