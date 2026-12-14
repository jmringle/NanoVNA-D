/* Matchet's screens as a state machine: events change the state (no drawing, no hardware), controls_draw draws
 * it. The NanoVNA and the simulator feed it the same events: jog left, right, press, and touch. The
 * calibration wizard reaches the hardware only through nanovna_ops_t, so the tests and the simulator fake it. */
#ifndef MATCHET_UI_H
#define MATCHET_UI_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { SCREEN_PRESETS, SCREEN_PRESET_DETAIL, SCREEN_CAL_RANGE, SCREEN_CAL_STEP, SCREEN_CAL_DONE, SCREEN_TUNE } screen_t;
typedef enum { UI_LEFT, UI_RIGHT, UI_PRESS, UI_TOUCH } ui_event_kind_t;
typedef struct { ui_event_kind_t kind; int x, y; } ui_event_t;  // x, y: a touch, portrait screen pixels

// The calibration standards, in the order the wizard asks for them.
typedef enum { STANDARD_OPEN, STANDARD_SHORT, STANDARD_LOAD } standard_t;

// What a measurement of a standard found.
typedef enum {
  MEASURED,            // taken
  READS_LIKE_OPEN,     // not taken: it reads like an OPEN (or nothing attached)
  READS_LIKE_SHORT,    // not taken
  READS_LIKE_LOAD,     // not taken
  MEASURE_FAILED,      // not taken: the sweep didn't complete
} cal_verdict_t;

typedef struct {
  // Sweep start..stop (Hz) with the standard on PORT 1 and keep its readings, unless the verdict isn't MEASURED.
  cal_verdict_t (*measure)(standard_t standard, uint32_t start, uint32_t stop);
  // Work out the calibration from the three standards and save it to flash slot `slot` (0-based).
  bool (*save)(unsigned slot, uint32_t start, uint32_t stop);
  // Put back the calibration that was in use before the wizard started measuring.
  void (*cancel)(void);
  // Tune Mode: sweep start..stop over and over; each finished sweep comes back through controls_sweep.
  void (*tune)(uint32_t start, uint32_t stop);
} nanovna_ops_t;  // a function left NULL hides what needs it (Calibrate, Tune)

#define TUNE_POINTS 101  // the most points a NanoVNA-H sweep has (nanovna.h SWEEP_POINTS_MAX)

typedef struct {
  float swr[TUNE_POINTS];  // the last finished sweep: SWR per point, start to stop
  unsigned count;          // its points; 0 before the first
  unsigned cursor;         // the point under the cursor
} tune_t;

typedef struct {
  screen_t screen;
  unsigned selected;     // the preset, an index into presets[] (tables.h)
  unsigned focus;        // the focused button or row on the current screen
  unsigned range;        // the calibration range picked (cal_ranges.h)
  standard_t standard;   // the wizard's current step
  cal_verdict_t verdict; // the last measurement's verdict, shown on the step screen
  bool measured;         // the wizard has measured something since it started (Cancel puts it back)
  bool saved;            // the done screen: saved, or not
  tune_t tune;
  const nanovna_ops_t *ops;
} ui_state_t;

void controls_init(ui_state_t *ui, const nanovna_ops_t *ops);
void controls_event(ui_state_t *ui, ui_event_t event);
void controls_draw(const ui_state_t *ui);
// A sweep finished in Tune Mode: its SWR per point (NULL or under 2 points: it didn't finish).
void controls_sweep(ui_state_t *ui, const float *swr, unsigned count);

#endif
