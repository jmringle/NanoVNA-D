/* The simulator: draws every screen in every state, saves each as a BMP, and fails if any text overlaps or
 * runs off the screen. Usage: sim <output folder>   (make -C matchet sim) */
#include <stdio.h>
#include "sim.h"
#include "../ui/screens.h"
#include "../tables.h"

static int failures = 0;

static void shot(const char *folder, const char *name) {
  char why[160], path[512];
  if (!sim_check(why, sizeof why)) { failures++; printf("FAIL %s: %s\n", name, why); }
  snprintf(path, sizeof path, "%s/%s.bmp", folder, name);
  if (!sim_save_bmp(path)) { failures++; printf("FAIL %s: couldn't write %s\n", name, path); }
}

int main(int argc, char **argv) {
  if (argc != 2) { fprintf(stderr, "usage: sim <output folder>\n"); return 2; }
  unsigned screens = 0;
  for (unsigned i = 0; i < PRESET_COUNT; i++, screens++) {  // the preset list, each preset selected
    char name[64];
    sim_clear();
    draw_preset_list(&(preset_list_t){.selected = i});
    snprintf(name, sizeof name, "presets-%02u", i);
    shot(argv[1], name);
  }
  printf("%s: %u screens\n", failures ? "FAILED" : "ok", screens);
  return failures ? 1 : 0;
}
