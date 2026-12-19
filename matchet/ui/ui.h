/* Matchet's screens as a state machine: events change the state (no drawing, no hardware), controls_draw draws
 * it. The NanoVNA and the simulator feed it the same events: jog left, right, press, and touch. The
 * calibration wizard reaches the hardware only through nanovna_ops_t, so the tests and the simulator fake it. */
#ifndef MATCHET_UI_H
#define MATCHET_UI_H

#include <stdbool.h>
#include <stdint.h>

// The antenna on a preset, picked on Chart for the trim amount (kept while the NanoVNA is on). Other:
// loaded or coiled antennas, which don't trim in proportion: only a percent.
typedef enum { ANTENNA_DIPOLE, ANTENNA_VERTICAL, ANTENNA_EFHW, ANTENNA_OTHER, ANTENNA_TYPES } antenna_t;
#define ANTENNA_PRESETS 32  // room for every preset (tables.h's PRESET_COUNT; the chart test checks it)

typedef enum { SCREEN_HOME, SCREEN_CHECK_MENU, SCREEN_PRESETS, SCREEN_PRESET_DETAIL, SCREEN_CAL_SLOT, SCREEN_CAL_RANGE, SCREEN_CAL_STEP, SCREEN_CAL_DONE, SCREEN_CHART, SCREEN_CHECK,
               SCREEN_TRANSFORMER_SETUP, SCREEN_TRANSFORMER, SCREEN_CABLE_SETUP, SCREEN_CABLE,
               SCREEN_SWEEP_SETUP, SCREEN_SWEEP, SCREEN_SETTINGS, SCREEN_DFU_ASK,
               SCREEN_FIELD, SCREEN_KEYPAD } screen_t;  // FIELD: a band's Chart as one big color and number (screens.h)
typedef enum { UI_LEFT, UI_RIGHT, UI_PRESS, UI_TOUCH } ui_event_kind_t;
typedef struct { ui_event_kind_t kind; int x, y; } ui_event_t;  // x, y: a touch, portrait screen pixels

// The calibration standards, in the order the wizard asks for them.
typedef enum { STANDARD_OPEN, STANDARD_SHORT, STANDARD_LOAD, STANDARD_THRU } standard_t;  // THRU: PORT 1 to PORT 2, optional

// What a measurement of a standard found.
typedef enum {
  MEASURED,            // taken
  READS_LIKE_OPEN,     // not taken: it reads like an OPEN (or nothing attached)
  READS_LIKE_SHORT,    // not taken
  READS_LIKE_LOAD,     // not taken
  OPEN_READ_LIKE_LOAD, // not taken, and step 1's OPEN thrown out: it read like a LOAD (found at SHORT)
  MEASURE_FAILED,      // not taken: the sweep didn't complete
  NOTHING_ARRIVES,     // not taken: THRU, but nothing reaches PORT 2
} cal_verdict_t;

typedef struct {
  // Sweep start..stop (Hz) with the standard on PORT 1 and keep its readings, unless the verdict isn't MEASURED.
  cal_verdict_t (*measure)(standard_t standard, uint32_t start, uint32_t stop);
  // Work out the calibration from the standards measured (THRU if it was) and save it to flash slot `slot` (0-based).
  bool (*save)(unsigned slot, uint32_t start, uint32_t stop);
  // Put back the calibration that was in use before the wizard started measuring.
  void (*cancel)(void);
  // What flash slot `slot` holds: false when it's empty (no saved calibration).
  bool (*slot)(unsigned slot, uint32_t *start, uint32_t *stop);
  // The slot the calibration in use came from, or -1 (made over USB and not saved: Cancel can't bring it back).
  int (*slot_in_use)(void);
  // Charts: sweep start..stop over and over; each finished sweep comes back through controls_sweep.
  void (*tune)(uint32_t start, uint32_t stop);
  // Stop sweeping until the next tune: leaving a test whose sweep goes outside the bands (the transformer's).
  void (*stop)(void);
  // The choke and loss tests: whether the calibration a sweep of start..stop would use corrects PORT 2 (has a
  // THRU, switched on, covering the range). NULL: taken as no.
  bool (*thru)(uint32_t start, uint32_t stop);
  // Settings: NanoVNA-D's touch calibration, saved to the settings area; returns when done.
  void (*touch_cal)(void);
  // Settings: the firmware update (DFU) mode; on the NanoVNA it doesn't return (power off and on to leave).
  void (*dfu)(void);
} nanovna_ops_t;  // a function left NULL hides what needs it (Calibrate; Tune and Chart; Settings' buttons)

#define TUNE_POINTS 101  // the most points a NanoVNA-H sweep has (nanovna.h SWEEP_POINTS_MAX)

typedef struct {
  float gamma[TUNE_POINTS][2];  // the last finished sweep: S11 (re, im) per point, start to stop
  unsigned count;          // its points; 0 before the first
  unsigned cursor;         // the point under the cursor
  unsigned top;            // Charts: the SWR scale's top (3, 5 or 10; 0 before the first sweep)
  bool over;               // Charts: the last sweep went over the top (nothing attached): the next goes
                           // straight to its own scale, not held at 10 against flicker
} tune_t;

// Antenna Check: a set of bands swept one after another, each summed up as it finishes.
#define CHECK_BANDS_MAX 10
enum { CHECK_DIP_IN, CHECK_DIP_BELOW, CHECK_DIP_ABOVE };  // where the sweep's lowest point is
typedef struct {
  uint8_t set, count, at;               // which set (check.h), its bands, the one being swept (count: done)
  uint8_t preset[CHECK_BANDS_MAX];      // the bands, as presets
  float best[CHECK_BANDS_MAX];          // each band's best SWR inside it (TUNE_NO_READING, TUNE_OFF_SCALE)
  uint8_t dip[CHECK_BANDS_MAX];         // CHECK_DIP_
} check_t;

// Test balun: what's tested (the transformer with a resistor on PORT 1; a choke or through loss, PORT 1 to 2).
enum { BALUN_TRANSFORMER, BALUN_CHOKE, BALUN_LOSS, BALUN_LOSS_PAIR, BALUN_WHATS };

// The balun test: what, the ratio and resistor picked (transformer.h), and the last sweep's band readings.
#define TRANSFORMER_BANDS 10
typedef struct {
  uint8_t what, ratio, resistor;
  bool swept, nothing;              // a sweep came in; every point of it read over 10 (S21: nothing arrived)
  bool thru;                        // choke, loss: the sweep's calibration corrects PORT 2 (ops->thru)
  uint16_t swr[TRANSFORMER_BANDS];  // the transformer: hundredths of SWR (transformer.h's _NONE and _OVER)
  int16_t value[TRANSFORMER_BANDS]; // choke: R in ohms; loss: hundredths of a dB (port2.h)
  uint8_t grade[TRANSFORMER_BANDS]; // choke: choke_rating_t; loss: loss_status_t
} transformer_t;

// The cable check: the coax and longest cable picked (cable.h), and the last sweep's result.
typedef struct {
  uint8_t coax, longest;
  bool swept, rough;   // rough: the phase is far from a line (not a plain open or short)
  bool echoes;         // the result shows distance to fault (its sweep is kept in tune.gamma), not the length
  uint8_t end;         // cable.h's CABLE_OPEN ...
  uint32_t length_mm;  // 0: not measured
  uint16_t loss[4];    // one way at 7, 14, 28, 50 MHz, hundredths of a dB (CABLE_LOSS_NONE)
} cable_t;

#define SWEEP_PAD_LEN 12  // the number pad's text: 4 digits, a point, 6 digits (1 Hz), the end

// Home's charts over any range (sweep.h): kept while the NanoVNA is on, never saved.
typedef struct {
  uint32_t start, stop;  // Hz
  uint8_t step;          // sweep_step_hz's
} sweep_t;

typedef struct {
  screen_t screen;
  unsigned selected;     // the preset, an index into presets[] (tables.h)
  unsigned focus;        // the focused button or row on the current screen
  unsigned range;        // the calibration range picked (cal_ranges.h)
  unsigned slot;         // the flash slot it's saved in: a wide range's own; a band's, the one chosen
  bool cal_from_settings; // the wizard came from Settings (a wide range): it goes back there, not to the band
  standard_t standard;   // the wizard's current step
  cal_verdict_t verdict; // the last measurement's verdict, shown on the step screen
  bool measured;         // the wizard has measured something since it started (Cancel puts it back)
  bool saved;            // the done screen: saved, or not
  tune_t tune;           // the last sweep, for Charts
  uint8_t antenna[ANTENNA_PRESETS];  // Charts: each preset's antenna type, for the trim in inches
  bool smith;            // Charts: the Smith chart, not the SWR graph (Home's charts too)
  bool list_back;        // the preset list: its Back row highlighted, not the preset
  uint8_t list_top;      // the preset list: the first row scrolled to (screens.h preset_list_fit)
  check_t check;         // Antenna Check
  transformer_t transformer;  // the transformer test
  cable_t cable;              // the cable check
  sweep_t sweep;              // Home's charts: their range
  char pad[SWEEP_PAD_LEN];    // the number pad: what's typed, in MHz (sweep.h sweep_pad_key)
  uint8_t pad_for;            // the number pad: SWEEP_START or SWEEP_STOP
  uint8_t pad_says;           // the number pad: why OK was refused (sweep.h SWEEP_PAD_), SWEEP_PAD_OK for nothing
  int16_t battery_mv;         // Home's battery, from the firmware (adc_vbat_read); 0 or less: not shown
  const nanovna_ops_t *ops;
} ui_state_t;

void controls_init(ui_state_t *ui, const nanovna_ops_t *ops);
void controls_event(ui_state_t *ui, ui_event_t event);
void controls_draw(const ui_state_t *ui);
// A sweep finished on a chart: S11 (re, im) per point, calibrated (NULL or under 2 points: it didn't finish).
void controls_sweep(ui_state_t *ui, const float (*gamma)[2], unsigned count);
// The same sweep's S21 (re, im) per point, PORT 1 to PORT 2, calibrated: for the choke and loss tests.
void controls_sweep_s21(ui_state_t *ui, const float (*s21)[2], unsigned count);
// The range being swept for the screen shown (Tune, Chart, the check's band): a sweep of another range
// (the computer's) isn't one of ours. False when nothing is.
bool controls_sweep_range(const ui_state_t *ui, uint32_t *start, uint32_t *stop);

#endif
