/* Matchet: the restricted-band check (the Matchet app's restricted.py, in C). The table is generated. */
#include "restricted.h"
#include "tables.h"

bool restricted_overlap(uint32_t start, uint32_t stop, uint32_t *low, uint32_t *high) {
  for (unsigned i = 0; i < RESTRICTED_COUNT; i++) {
    if (start <= restricted_bands[i].high && stop >= restricted_bands[i].low) {
      *low = restricted_bands[i].low;
      *high = restricted_bands[i].high;
      return true;
    }
  }
  return false;
}
