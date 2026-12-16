/* Text built into a buffer without the C library's printf (it needs a heap the NanoVNA doesn't have): one copy
 * for every screen and format (2026-12-16: tune.c, sweep.c and screens.c each had their own).
 * Each appends what fits and keeps the buffer ended; *p is where the next part goes, end is one past the buffer. */
#ifndef MATCHET_TEXT_H
#define MATCHET_TEXT_H

#include <stdint.h>

void put(char **p, char *end, const char *s);
void put_uint(char **p, char *end, uint32_t v, int digits);  // at least `digits` digits: 7, 3 -> "007"

#endif
