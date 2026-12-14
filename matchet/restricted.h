/* Matchet: does a sweep touch a 47 CFR 15.205(a) restricted band? A hit gets a notice, never a refusal. */
#ifndef MATCHET_RESTRICTED_H
#define MATCHET_RESTRICTED_H

#include <stdbool.h>
#include <stdint.h>

// True if start..stop (Hz) touches a restricted band, edges included; *low, *high get the first one.
bool restricted_overlap(uint32_t start, uint32_t stop, uint32_t *low, uint32_t *high);

#endif
