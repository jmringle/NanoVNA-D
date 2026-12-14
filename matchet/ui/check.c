/* Antenna Check's sets of bands, by preset name (check.h). */
#include <string.h>
#include "check.h"
#include "../tables.h"

static const char *const hf[] = {"160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m"};
static const char *const vhf[] = {"6m", "2m", "1.25m", "70cm"};

unsigned check_set(unsigned set, unsigned *at) {
  const char *const *names = set == CHECK_HF ? hf : set == CHECK_VHF ? vhf : NULL;
  const unsigned n = set == CHECK_HF ? sizeof hf / sizeof hf[0] : set == CHECK_VHF ? sizeof vhf / sizeof vhf[0] : 0;
  unsigned found = 0;
  for (unsigned k = 0; k < n && found < CHECK_BANDS_MAX; k++)
    for (unsigned i = 0; i < PRESET_COUNT; i++)
      if (strcmp(presets[i].name, names[k]) == 0) { at[found++] = i; break; }
  return found;
}

const char *check_set_title(unsigned set) {
  return set == CHECK_HF ? "Check HF bands" : set == CHECK_VHF ? "Check VHF/UHF" : "";
}
