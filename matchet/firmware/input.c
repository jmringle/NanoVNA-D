/*
 * Matchet's input on the NanoVNA: the jog switch and the touch panel, feeding Matchet's controls.
 *
 * The drivers (buttons, software touch, the ADC watchdog that wakes on a press, touch calibration) are
 * NanoVNA-D's, from ui.c, by DiSlord and the NanoVNA authors (GPL-3.0-or-later), kept as they were except where marked.
 * What changed: events go to controls_event (ui/ui.h) in place of NanoVNA-D's menus, touches are turned to
 * Matchet's portrait screen (firmware/lcd_map.h), and the flip-display mode is left out.
 */
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "../../nanovna.h"

#include "../ui/gfx.h"
#include "../ui/screens.h"
#include "../ui/sweep.h"
#include "../ui/jog.h"
#include "../ui/ui.h"
#include "lcd_map.h"
#include "../tables.h"

#pragma GCC optimize ("Os")

// Jog events (ui.c)
#define EVT_BUTTON_SINGLE_CLICK     0x01
#define EVT_UP                      0x10
#define EVT_DOWN                    0x20
#define BUTTON_DEBOUNCE_TICKS       MS2ST( 20)

#define BUTTON_DOWN                 (1<<GPIOA_LEVER1)
#define BUTTON_PUSH                 (1<<GPIOA_PUSH)
#define BUTTON_UP                   (1<<GPIOA_LEVER2)
#define READ_BUTTONS()              (palReadPort(GPIOA) & (BUTTON_DOWN | BUTTON_PUSH | BUTTON_UP))

static uint16_t  last_button = 0b0000;
static systime_t last_button_down_ticks;

// Touch events (ui.c)
#define EVT_TOUCH_NONE              0
#define EVT_TOUCH_DOWN              1
#define EVT_TOUCH_PRESSED           2
#define EVT_TOUCH_RELEASED          3

#define TOUCH_INTERRUPT_ENABLED     1
static uint8_t touch_status_flag = 0;
static uint8_t last_touch_status = EVT_TOUCH_NONE;
static int16_t last_touch_x;
static int16_t last_touch_y;
uint8_t operation_requested = OP_NONE;

// The calibration marks, in landscape LCD pixels from the corners (icons_menu.c, 320 x 240 LCD): the same
// points as NanoVNA-D, so a calibration already saved on the unit stays valid.
#define CALIBRATION_OFFSET 16

#include "firmware.h"

static ui_state_t state;
static bool redraw = true;
// Tune Mode redraws only the lines that changed (a whole-screen redraw after each sweep flashes): what's
// on the LCD, while it's Tune Mode's and nothing has drawn over it.
// Charts do the same with the trace. One screen at a time, so they share the memory.
static union { tune_view_t tune; chart_view_t chart; check_view_t check; transformer_view_t transformer;
                cable_shown_t cable; } shown;
static bool view_on_lcd;  // shown.<screen> is what's on the LCD

static void redraw_all(void) { redraw = true; view_on_lcd = false; }
void matchet_request_redraw(void) { redraw_all(); }

static uint16_t btn_check(void)
{
  systime_t ticks;
  // Debounce input
  while(TRUE){
    ticks = chVTGetSystemTimeX();
    if(ticks - last_button_down_ticks > BUTTON_DEBOUNCE_TICKS)
      break;
    chThdSleepMilliseconds(2);
  }
  uint16_t status = 0;
  uint16_t cur_button = READ_BUTTONS();
  // Detect only changed and pressed buttons
  uint16_t button_set = (last_button ^ cur_button) & cur_button;
  last_button_down_ticks = ticks;
  last_button = cur_button;

  if (button_set & BUTTON_PUSH)
    status |= EVT_BUTTON_SINGLE_CLICK;
  if (button_set & BUTTON_UP)
    status |= EVT_UP;
  if (button_set & BUTTON_DOWN)
    status |= EVT_DOWN;
  return status;
}

//*******************************************************************************
// Software Touch module (ui.c)
//*******************************************************************************
static int
touch_measure_y(void)
{
  // drive low to high on X line (coordinates from top to bottom)
  palClearPad(GPIOB, GPIOB_XN);
  // open Y line (At this state after touch_prepare_sense)
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_INPUT_ANALOG);   // <- ADC_TOUCH_Y channel
  return adc_single_read(ADC_TOUCH_Y);
}

static int
touch_measure_x(void)
{
  // drive high to low on Y line (coordinates from left to right)
  palSetPad(GPIOB, GPIOB_YN);
  palClearPad(GPIOA, GPIOA_YP);
  // Set Y line as output
  palSetPadMode(GPIOB, GPIOB_YN, PAL_MODE_OUTPUT_PUSHPULL);
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_OUTPUT_PUSHPULL);
  // Set X line as input
  palSetPadMode(GPIOB, GPIOB_XN, PAL_MODE_INPUT);        // Hi-z mode
  palSetPadMode(GPIOA, GPIOA_XP, PAL_MODE_INPUT_ANALOG); // <- ADC_TOUCH_X channel
  return adc_single_read(ADC_TOUCH_X);
}

static inline int
touch_status(void)
{
  return adc_single_read(ADC_TOUCH_Y) > TOUCH_THRESHOLD;
}

static void
touch_prepare_sense(void)
{
  // Set Y line as input
  palSetPadMode(GPIOB, GPIOB_YN, PAL_MODE_INPUT);          // Hi-z mode
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_INPUT_PULLDOWN); // Use pull
  // drive high on X line (for touch sense on Y)
  palSetPad(GPIOB, GPIOB_XN);
  palSetPad(GPIOA, GPIOA_XP);
  // force high X line
  palSetPadMode(GPIOB, GPIOB_XN, PAL_MODE_OUTPUT_PUSHPULL);
  palSetPadMode(GPIOA, GPIOA_XP, PAL_MODE_OUTPUT_PUSHPULL);
}

#ifdef __REMOTE_DESKTOP__
// The touch and release USB commands: a press from the computer, in landscape LCD pixels as NanoVNA-D takes them.
static uint8_t touch_remote = REMOTE_NONE;
void remote_touch_set(uint16_t state, int16_t x, int16_t y) {
  touch_remote = state;
  if (x!=-1) last_touch_x = x;
  if (y!=-1) last_touch_y = y;
  handle_touch_interrupt();
}
#endif

static void
touch_start_watchdog(void)
{
  if (touch_status_flag&TOUCH_INTERRUPT_ENABLED) return;
  touch_status_flag^=TOUCH_INTERRUPT_ENABLED;
  adc_start_analog_watchdog();
#ifdef __REMOTE_DESKTOP__
  touch_remote = REMOTE_NONE;
#endif
}

static void
touch_stop_watchdog(void)
{
  if (!(touch_status_flag&TOUCH_INTERRUPT_ENABLED)) return;
  touch_status_flag^=TOUCH_INTERRUPT_ENABLED;
  adc_stop_analog_watchdog();
}

// Touch panel timer check (check press frequency 20Hz)
#if HAL_USE_GPT == TRUE
static const GPTConfig gpt3cfg = {
  1000,   // 1kHz timer clock.
  NULL,   // Timer callback.
  0x0020, // CR2:MMS=02 to output TRGO
  0
};
static void init_Timers(void) {
  gptStart(&GPTD3, &gpt3cfg);         // Init timer 3
  gptStartContinuous(&GPTD3, 10);     // Start timer 10ms period (use 1kHz clock)
}
#else
static void init_Timers(void) {
  initTimers();
  startTimer(TIM3, 10);               // Start timer 10ms period (use 1kHz clock)
}
#endif

static void touch_init(void){
  // Prepare pin for measure touch event
  touch_prepare_sense();
  // Start touch interrupt, used timer_3 ADC check threshold:
  init_Timers();
  touch_start_watchdog();             // Start ADC watchdog (measure by timer 3 interval and trigger interrupt if touch pressed)
}

static int
touch_check(void)
{
  touch_stop_watchdog();

  int stat = touch_status();
  if (stat) {
    int y = touch_measure_y();
    int x = touch_measure_x();
    touch_prepare_sense();
    if (touch_status())
    {
      last_touch_x = x;
      last_touch_y = y;
    }
#ifdef __REMOTE_DESKTOP__
    touch_remote = REMOTE_NONE;
  } else {
    stat = touch_remote == REMOTE_PRESS;
#endif
  }

  if (stat != last_touch_status) {
    last_touch_status = stat;
    return stat ? EVT_TOUCH_PRESSED : EVT_TOUCH_RELEASED;
  }
  return stat ? EVT_TOUCH_DOWN : EVT_TOUCH_NONE;
}

static inline void touch_wait_release(void) {
  while (touch_check() != EVT_TOUCH_RELEASED)
    ;
}

// The last touch in landscape LCD pixels, from the calibration (ui.c touch_position, without flip).
static void touch_landscape(int *x, int *y) {
#ifdef __REMOTE_DESKTOP__
  if (touch_remote != REMOTE_NONE) {
    *x = last_touch_x;
    *y = last_touch_y;
    return;
  }
#endif
  int tx, ty;
  tx = (LCD_WIDTH - 1 - 2 * CALIBRATION_OFFSET)*(last_touch_x - config._touch_cal[0]) / (config._touch_cal[2] - config._touch_cal[0]) + CALIBRATION_OFFSET;
  if (tx<0) tx = 0; else if (tx>=LCD_WIDTH ) tx = LCD_WIDTH -1;
  ty = (LCD_HEIGHT- 1 - 2 * CALIBRATION_OFFSET)*(last_touch_y - config._touch_cal[1]) / (config._touch_cal[3] - config._touch_cal[1]) + CALIBRATION_OFFSET;
  if (ty<0) ty = 0; else if (ty>=LCD_HEIGHT) ty = LCD_HEIGHT-1;
  *x = tx;
  *y = ty;
}

static void touch_portrait(int *x, int *y) {
  int lx, ly;
  touch_landscape(&lx, &ly);
  lcd_map_touch(lx, ly, x, y);
}

//*******************************************************************************
// Entry points main.c calls (nanovna.h, ui.c section)
//*******************************************************************************

// Touch calibration (the touchcal USB command): a cross at each of NanoVNA-D's two calibration points.
static void calibration_point(int lx, int ly, int16_t *data) {
  int x, y;
  lcd_map_touch(lx, ly, &x, &y);
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_fill(x - 6, y, 13, 1, COLOR_WHITE);
  gfx_fill(x, y - 6, 1, 13, COLOR_WHITE);
  gfx_text(40, SCREEN_H / 2, "Touch the cross", &font_body, COLOR_WHITE);
  touch_wait_release();
  data[0] = last_touch_x;
  data[1] = last_touch_y;
}

void ui_touch_cal_exec(void) {
  calibration_point(CALIBRATION_OFFSET, CALIBRATION_OFFSET, &config._touch_cal[0]);
  calibration_point(LCD_WIDTH - 1 - CALIBRATION_OFFSET, LCD_HEIGHT - 1 - CALIBRATION_OFFSET, &config._touch_cal[2]);
  redraw_all();  // it drew over the screen
}

// The touchtest USB command: a dot wherever the panel is touched, until the jog is pressed.
void ui_touch_draw_test(void) {
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, "Touch test: press jog to end", &font_body, COLOR_WHITE);
  while (!(btn_check() & EVT_BUTTON_SINGLE_CLICK)) {
    if (touch_check() == EVT_TOUCH_DOWN) {
      int x, y;
      touch_portrait(&x, &y);
      gfx_fill(x - 1, y - 1, 3, 3, COLOR_NOTICE);
    }
    chThdSleepMilliseconds(20);
  }
  redraw_all();  // it drew over the screen
}

// The msg USB command: delay 0 waits for a press, as in NanoVNA-D.
void ui_message_box(const char *header, const char *text, uint32_t delay) {
  draw_message(header, text);
  do {
    chThdSleepMilliseconds(delay == 0 ? 50 : delay);
  } while (delay == 0 && btn_check() != EVT_BUTTON_SINGLE_CLICK && touch_check() != EVT_TOUCH_PRESSED);
  redraw_all();  // it drew over the screen
}

#ifdef __DFU_SOFTWARE_MODE__
// reset dfu (the USB command the flasher uses): Matchet's DFU screen, then the bootloader.
void ui_enter_dfu(void) {
  touch_stop_watchdog();
  draw_dfu();
  boardDFUEnter();
}
#endif

// Holding the lever tilted repeats the step (ui/jog.h). The lever interrupts only as it goes over, and with
// nothing sweeping the loop sleeps until an interrupt: while it's held, this timer wakes it every 20 ms.
// It runs in the timer's interrupt. This ChibiOS releases the kernel lock before calling it (chvt.h,
// chVTDoTickI), so it takes the lock to set itself again. It only asks, as the lever's own interrupt does.
#define LEVER (BUTTON_UP | BUTTON_DOWN)
#define HOLD_POLL MS2ST(20)
static virtual_timer_t hold_timer;
static void hold_tick(void *p) {
  (void)p;
  if (!(READ_BUTTONS() & LEVER)) return;  // let go: no more
  operation_requested |= OP_LEVER;
  chSysLockFromISR();
  chVTSetI(&hold_timer, HOLD_POLL, hold_tick, NULL);
  chSysUnlockFromISR();
}

static uint16_t held_lever;       // the lever's way while it's held (BUTTON_UP or _DOWN), 0 once let go
static systime_t held_since, last_repeat;
static bool repeated;
// Ticks to ms without ChibiOS's ST2MS, which overflows past ~43 s at 100 kHz.
static uint32_t ticks_ms(systime_t ticks) { return (uint32_t)ticks / (CH_CFG_ST_FREQUENCY / 1000); }

static void process_jog(void) {
  uint16_t status = btn_check();
  const systime_t now = chVTGetSystemTimeX();
  const uint16_t lever = READ_BUTTONS() & LEVER;
  if (status & (EVT_UP | EVT_DOWN)) {  // tilted (again, or the other way): the hold starts over
    held_since = now;
    repeated = false;
    chVTSet(&hold_timer, HOLD_POLL, hold_tick, NULL);
  } else if (lever && lever == held_lever &&
             jog_repeat_due(ticks_ms(now - held_since), ticks_ms(now - last_repeat), repeated)) {
    status |= lever & BUTTON_UP ? EVT_UP : EVT_DOWN;
    last_repeat = now;
    repeated = true;
  }
  held_lever = lever == BUTTON_UP || lever == BUTTON_DOWN ? lever : 0;  // both ways at once: neither
  // TODO(unit): which way the lever goes once the screen is portrait. Down (lever 1) is previous, as in NanoVNA-D.
  if (status & EVT_DOWN)                controls_event(&state, (ui_event_t){.kind = UI_LEFT});
  if (status & EVT_UP)                  controls_event(&state, (ui_event_t){.kind = UI_RIGHT});
  if (status & EVT_BUTTON_SINGLE_CLICK) controls_event(&state, (ui_event_t){.kind = UI_PRESS});
  if (status) redraw = true;
}

static void process_touch(void) {
  if (touch_check() != EVT_TOUCH_PRESSED) return;  // a press, not each moment the finger stays down
  int x, y;
  touch_portrait(&x, &y);
  controls_event(&state, (ui_event_t){.kind = UI_TOUCH, .x = x, .y = y});
  redraw = true;
}

void ui_process(void) {
  if (operation_requested&OP_LEVER)
    process_jog();
  // The jog and the panel wake the firmware on a press, never on a release (ui.c waits for the release
  // instead, which would block the touch and release USB commands: they run on this thread). Without
  // seeing the release, the next press looks like the same press still held, and is lost. So look again
  // after every sweep: a button no longer held is cleared (only cleared, so a new press can't be lost),
  // and while a finger is down the panel is read until it lifts.
  last_button &= READ_BUTTONS();
  // Home's battery: NanoVNA-D's own reading (cached by it between measurements); redrawn only when what it
  // shows changes, so its noise doesn't flicker.
  if (state.screen == SCREEN_HOME) {
    const int16_t mv = adc_vbat_read();
    if (!battery_looks_same(mv, state.battery_mv)) redraw = true;
    state.battery_mv = mv;
  }
  if ((operation_requested&OP_TOUCH) || last_touch_status != EVT_TOUCH_NONE)
    process_touch();

  touch_start_watchdog();
  operation_requested = OP_NONE;
}

void handle_button_interrupt(uint16_t channel) {
  (void)channel;
  operation_requested|= OP_LEVER;
}

void handle_touch_interrupt(void) {
  operation_requested|= OP_TOUCH;
}

#if HAL_USE_EXT == TRUE
#error "Matchet uses NanoVNA-D's own EXT code (HAL_USE_EXT FALSE, halconf.h)"
#else
static void init_EXT(void) {
  // Activates the EXT driver 1.
  extStart();
  ext_channel_enable(1, EXT_CH_MODE_RISING_EDGE | EXT_MODE_GPIOA);
  ext_channel_enable(2, EXT_CH_MODE_RISING_EDGE | EXT_MODE_GPIOA);
  ext_channel_enable(3, EXT_CH_MODE_RISING_EDGE | EXT_MODE_GPIOA);
}
#endif

// Tune Mode on the NanoVNA: sweep the preset's range; the main loop keeps sweeping it. The sweep that
// finishes in the same loop as the change was of the old range, so it's skipped.
static bool skip_next_sweep;

// The calibration a sweep uses (on-device criterion 12): one made and not saved stays while it covers the
// sweep (made over USB, or just now); otherwise the saved slot whose calibration covers it, the narrowest.
static bool slot_info(unsigned slot, uint32_t *start, uint32_t *stop);
static void use_best_calibration(uint32_t start, uint32_t stop) {
  if (lastsaveid == NO_SAVE_SLOT && (cal_status & CALSTAT_APPLY) && cal_frequency0 <= start && cal_frequency1 >= stop)
    return;
  cal_slot_t slots[SAVEAREA_MAX];
  for (unsigned i = 0; i < SAVEAREA_MAX; i++) slots[i].saved = slot_info(i, &slots[i].start, &slots[i].stop);
  const int best = cal_pick_slot(start, stop, slots, SAVEAREA_MAX);
  if (best >= 0 && (uint16_t)best != lastsaveid) load_properties((uint32_t)best);
}

static void tune_sweep(uint32_t start, uint32_t stop) {
  use_best_calibration(start, stop);
  skip_next_sweep = true;
  set_sweep_frequency(ST_START, start);  // start first: NanoVNA-D only ever raises the stop to meet it
  set_sweep_frequency(ST_STOP, stop);
  sweep_mode |= SWEEP_ENABLE;  // resume (main.c's resume_sweep is static): after the transformer's stop or a computer's pause
}

// Leaving the transformer test or the cable check: no more sweeps (well outside the bands) until the next tune.
static void stop_sweep(void) { pause_sweep(); }

// Home's charts sweep any range the setup allows: it must be NanoVNA-D's own, or set_sweep_frequency would
// quietly clamp it and every sweep would look like another range's (matchet_sweep_done drops those).
_Static_assert(SWEEP_MIN_HZ == FREQUENCY_MIN && SWEEP_MAX_HZ == FREQUENCY_MAX, "Matchet's sweep limits are NanoVNA-D's");
_Static_assert(SWEEP_HARMONICS_HZ == FREQUENCY_THRESHOLD, "the harmonics line starts where NanoVNA-D's harmonics do");

// Settings' touch calibration: NanoVNA-D's crosses, then saved to the settings area as its Config, Save does
// (config_save: never the calibration slots or the program). The touchcal USB command leaves the saving to
// saveconfig, as in NanoVNA-D.
// A tap on Touch calibration starts it while the finger is still down (Matchet acts on the press): without
// waiting for that finger to lift, the first cross took the tap's lift as its touch (found on the unit
// 2026-12-15). ui.c's menus wait for the lift too. A result that can't be right (ui/cal_check.c) isn't kept.
static void touch_cal_and_save(void) {
  int16_t before[4];
  memcpy(before, config._touch_cal, sizeof before);
  while (touch_check() == EVT_TOUCH_DOWN) chThdSleepMilliseconds(10);  // ends at the lift (or at once: the jog)
  ui_touch_cal_exec();
  if (touch_cal_ok(config._touch_cal)) {
    config_save();
    return;
  }
  memcpy(config._touch_cal, before, sizeof before);
  ui_message_box("Touch calibration not kept", "Touch each cross: try again", 2500);
}

// The calibration wizard (ui/controls.c), with NanoVNA-D's own calibration code: cal_collect measures a
// standard raw into cal_data, cal_done works out the error terms, caldata_save writes the slot (the
// calibration area only). The checks on the raw readings are ui/cal_check.c, tested on the PC.
#include "../ui/cal_ranges.h"
_Static_assert(CAL_RANGE_COUNT == SAVEAREA_MAX, "one calibration range per flash slot");
static uint16_t slot_before = NO_SAVE_SLOT;  // the slot in use when the wizard started measuring
static bool wizard_measuring;

static bool slot_info(unsigned slot, uint32_t *start, uint32_t *stop) {
  const properties_t *p = get_properties(slot);
  if (!p || !(p->_cal_status & CALSTAT_APPLY)) return false;  // empty, or settings saved without a calibration
  *start = p->_cal_frequency0;
  *stop = p->_cal_frequency1;
  return true;
}

// -1 only when a calibration is applied that no slot holds (Cancel can't bring it back).
static int slot_in_use(void) {
  if (lastsaveid != NO_SAVE_SLOT) return lastsaveid;
  return (cal_status & CALSTAT_APPLY) ? -1 : 0;
}

static cal_verdict_t cal_measure(standard_t standard, uint32_t start, uint32_t stop) {
  static const uint8_t type[] = {CAL_OPEN, CAL_SHORT, CAL_LOAD, CAL_THRU};
  static const uint16_t flag[] = {CALSTAT_OPEN, CALSTAT_SHORT, CALSTAT_LOAD, CALSTAT_THRU};
  if (standard > STANDARD_THRU) return MEASURE_FAILED;
  if (standard == STANDARD_OPEN) {  // a new calibration over the range (as `cal reset`)
    if (!wizard_measuring) slot_before = lastsaveid;
    wizard_measuring = true;
    pause_sweep();
    set_sweep_frequency(ST_START, start);
    set_sweep_frequency(ST_STOP, stop);
    cal_status = 0;
  }
  cal_collect(type[standard]);
  const cal_verdict_t v = cal_check(standard, (const float (*)[2])cal_data[type[standard]],
                                    (const float (*)[2])cal_data[CAL_OPEN], (const float (*)[2])cal_data[CAL_SHORT], sweep_points);
  if (v != MEASURED) cal_status &= ~flag[standard];  // not taken: cal_done mustn't use it (a THRU then skipped)
  return v;
}

static bool cal_save(unsigned slot, uint32_t start, uint32_t stop) {
  (void)start;
  (void)stop;
  wizard_measuring = false;
  cal_done();
  if (caldata_save(slot) != 0) return false;
  // Read it back: NanoVNA-D doesn't check what the flash took.
  return memcmp((const void *)(SAVE_PROP_CONFIG_ADDR + slot * SAVE_PROP_CONFIG_SIZE), &current_props, sizeof current_props) == 0;
}

// Cancel, or a save that failed: the slot in use before; with none, no calibration until a sweep picks one.
static void cal_cancel(void) {
  wizard_measuring = false;
  if (slot_before != NO_SAVE_SLOT && load_properties(slot_before) == 0) return;
  cal_status = 0;
  lastsaveid = NO_SAVE_SLOT;
}

// The choke and loss tests: whether the calibration a sweep of start..stop will use (use_best_calibration's
// pick, without loading it) has a THRU. Without one cal_done sets the transmission term to 1, so S21 comes
// through uncorrected.
static bool thru_for(uint32_t start, uint32_t stop) {
  if (lastsaveid == NO_SAVE_SLOT && (cal_status & CALSTAT_APPLY) && cal_frequency0 <= start && cal_frequency1 >= stop)
    return cal_status & CALSTAT_THRU;
  cal_slot_t slots[SAVEAREA_MAX];
  for (unsigned i = 0; i < SAVEAREA_MAX; i++) slots[i].saved = slot_info(i, &slots[i].start, &slots[i].stop);
  const int best = cal_pick_slot(start, stop, slots, SAVEAREA_MAX);
  if (best >= 0) return get_properties((uint32_t)best)->_cal_status & CALSTAT_THRU;  // it covers the range
  // None covers it: the one in use stays, which doesn't cover it either.
  return false;
}

static const nanovna_ops_t ops = {.tune = tune_sweep, .stop = stop_sweep, .touch_cal = touch_cal_and_save,
                                  .measure = cal_measure, .save = cal_save, .cancel = cal_cancel,
                                  .slot = slot_info, .slot_in_use = slot_in_use, .thru = thru_for,
#ifdef __DFU_SOFTWARE_MODE__
                                  .dfu = ui_enter_dfu,
#endif
};

// A sweep finished (main.c asks for REDRAW_PLOT): in Tune Mode, Charts or Antenna Check, its S11 per point
// (measured[0], already calibrated) goes to the controls, which work out SWR (ui/tune.c, tested on the PC);
// S21 (measured[1]: NanoVNA-D sweeps both ports every time, get_sweep_mask) to the choke and loss tests.
// The check asks for its next band from in here: the skip covers that change too.
void matchet_sweep_done(void) {
  uint32_t start, stop;
  if (!controls_sweep_range(&state, &start, &stop)) return;  // not a sweeping screen
  if (skip_next_sweep) { skip_next_sweep = false; return; }
  if (frequency0 != start || frequency1 != stop) return;  // another range (the computer's scan)
  controls_sweep(&state, (const float (*)[2])measured[0], sweep_points);
  controls_sweep_s21(&state, (const float (*)[2])measured[1], sweep_points);
  redraw = true;
}

void ui_init(void) {
  adc_init();  // also the fork's fix for the STM32F0 ADC erratum (GCC 13 freeze): keep it first
  // Activates the EXT driver 1.
  init_EXT();
  // Init touch subsystem
  touch_init();
#ifdef  __LCD_BRIGHTNESS__
  lcd_setBrightness(config._brightness);
#endif
  chVTObjectInit(&hold_timer);
  controls_init(&state, &ops);
  draw_splash();  // Matchet's icon and name for a second at power-on (the first sweep waits: nothing's lost)
  chThdSleepMilliseconds(1000);
  redraw_all();
}

// After each sweep (main.c): redraw Matchet's screen when something changed it.
void draw_all(void) {
  if (!redraw) return;
  redraw = false;
  static screen_t shown_screen;
  if (state.screen != shown_screen) view_on_lcd = false;  // another screen: draw it whole
  shown_screen = state.screen;
  if (state.screen == SCREEN_TUNE) {
    draw_tune_update(state.selected, &state.tune, &shown.tune, view_on_lcd);
  } else if (state.screen == SCREEN_CHART || state.screen == SCREEN_SWEEP) {
    draw_chart_update(&state, &shown.chart, view_on_lcd);
  } else if (state.screen == SCREEN_CHECK) {
    draw_check_update(&state, &shown.check, view_on_lcd);
  } else if (state.screen == SCREEN_TRANSFORMER) {
    draw_transformer_update(&state, &shown.transformer, view_on_lcd);
  } else if (state.screen == SCREEN_CABLE) {
    draw_cable_update(&state, &shown.cable, view_on_lcd);
  } else {
    screens_keep(view_on_lcd);  // the same screen still on the LCD: repaint what changed, without a flash
    controls_draw(&state);
    screens_keep(false);
  }
  view_on_lcd = true;
}
