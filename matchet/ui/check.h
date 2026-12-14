/* Antenna Check's sets of bands (Radio repo, matchet/docs/plans/handheld-ui.md, Antenna Check criteria). */
#ifndef MATCHET_CHECK_H
#define MATCHET_CHECK_H

#include "ui.h"

enum { CHECK_HF = 1, CHECK_VHF = 2 };  // ui_state_t.list_check and check_t.set; 0: none

// The presets in a set, in order, into `at` (CHECK_BANDS_MAX of room); how many (0: no such set).
unsigned check_set(unsigned set, unsigned *at);
const char *check_set_title(unsigned set);  // "Check HF bands", "Check VHF/UHF"

// The check screen's focus: its rows 0 to count - 1, then Back, then Again.
#define CHECK_FOCUS_BACK(count) ((unsigned)(count))
#define CHECK_FOCUS_AGAIN(count) ((unsigned)(count) + 1u)

#endif
