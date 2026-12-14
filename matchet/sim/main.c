/* The simulator: draws every screen in every state, saves each as a BMP, and fails if any text overlaps or
 * runs off the screen. Usage: sim <output folder>   (make -C matchet sim) */
#include <stdio.h>
#include "sim.h"
#include "../ui/ui.h"
#include "../tables.h"

static int failures = 0;

static void shot(const ui_state_t *ui, const char *folder, const char *name) {
  char why[160], path[512];
  sim_clear();
  controls_draw(ui);
  if (!sim_check(why, sizeof why)) { failures++; printf("FAIL %s: %s\n", name, why); }
  snprintf(path, sizeof path, "%s/%s.bmp", folder, name);
  if (!sim_save_bmp(path)) { failures++; printf("FAIL %s: couldn't write %s\n", name, path); }
}

// Every path so far, with the jog alone: down the list, opening each preset and coming back.
int main(int argc, char **argv) {
  if (argc != 2) { fprintf(stderr, "usage: sim <output folder>\n"); return 2; }
  ui_state_t ui;
  controls_init(&ui);
  unsigned screens = 0;
  for (unsigned i = 0; i < PRESET_COUNT; i++) {
    char name[64];
    snprintf(name, sizeof name, "presets-%02u", i);
    shot(&ui, argv[1], name);
    controls_event(&ui, (ui_event_t){.kind = UI_PRESS});
    snprintf(name, sizeof name, "preset-%02u", i);
    shot(&ui, argv[1], name);
    controls_event(&ui, (ui_event_t){.kind = UI_PRESS});
    controls_event(&ui, (ui_event_t){.kind = UI_RIGHT});
    screens += 2;
  }
  printf("%s: %u screens\n", failures ? "FAILED" : "ok", screens);
  return failures ? 1 : 0;
}
