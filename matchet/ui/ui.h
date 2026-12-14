/* Matchet's screens as a state machine: events change the state (no drawing, no hardware), ui_draw draws
 * it. The NanoVNA and the simulator feed it the same events: jog left, right, press, and touch. */
#ifndef MATCHET_UI_H
#define MATCHET_UI_H

typedef enum { SCREEN_PRESETS, SCREEN_PRESET_DETAIL } screen_t;
typedef enum { UI_LEFT, UI_RIGHT, UI_PRESS, UI_TOUCH } ui_event_kind_t;
typedef struct { ui_event_kind_t kind; int x, y; } ui_event_t;  // x, y: a touch, portrait screen pixels

typedef struct {
  screen_t screen;
  unsigned selected;  // the preset, an index into presets[] (tables.h)
} ui_state_t;

void ui_init(ui_state_t *ui);
void ui_event(ui_state_t *ui, ui_event_t event);
void ui_draw(const ui_state_t *ui);

#endif
