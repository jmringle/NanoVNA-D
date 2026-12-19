/* Matchet's screens, each drawn from plain data (no hardware calls), so the NanoVNA and the simulator run
 * the same code. Each screen's layout also answers where a touch lands, so touch and drawing agree. */
#ifndef MATCHET_SCREENS_H
#define MATCHET_SCREENS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Home and the check menu: a title and one column of full-width buttons, `focus` lit.
void draw_menu(const char *title, const char *const *labels, unsigned count, unsigned focus);
int menu_button_at(unsigned count, int x, int y);  // the button under a touch, or -1
// Settings' firmware update question: Back and Enter as a menu, and what Enter does under them.
void draw_dfu_ask(unsigned focus);

// The list: a Back row, then the presets. `back`: the Back row is lit, not the preset `selected` (an index
// into presets[], tables.h).
// top: the first row scrolled to (0: Back), kept by the controls; drawn so the highlighted row always shows.
typedef struct { unsigned selected; bool back; unsigned top; } preset_list_t;

void draw_preset_list(const preset_list_t *list);
// The row under a touch (0: Back), PRESET_LIST_ABOVE or _BELOW (the More rows), or -1.
#define PRESET_LIST_ABOVE (-2)
#define PRESET_LIST_BELOW (-3)
int preset_list_row_at(const preset_list_t *list, int x, int y);
// The list's top row after the jog moved the highlight to `lit`: scrolled just enough to show it.
unsigned preset_list_fit(unsigned top, unsigned lit);
// A page down or up (a tap on More below or above): the new top; *lit the first row it shows, a preset.
unsigned preset_list_page(unsigned top, bool down, unsigned *lit);

#include "ui.h"
#include "cable.h"
#include "cal_check.h"
#include "gfx.h"

// The detail screen's buttons: Back and Tune along the bottom, Calibrate across above them. A button is
// left out when there's no NanoVNA function for it; `focus` is the one the jog is on.
enum { BUTTON_BACK, BUTTON_CHART, BUTTON_CALIBRATE };
void draw_preset_detail(unsigned preset, unsigned focus, bool can_tune, bool can_calibrate);
int preset_detail_button_at(int x, int y, bool can_tune, bool can_calibrate);  // a BUTTON_, or -1

// The ranges, then Cancel (row CAL_RANGE_COUNT); `slot`: what the focused range's slot holds now (NULL: not known).
void draw_cal_range(unsigned preset, unsigned focus, const cal_slot_t *slot);
int cal_range_row_at(int x, int y);                     // the row under a touch, or -1
// Which slot a band's calibration goes in (user 2026-12-17): each slot with what it holds (`slots`: NULL when
// the firmware can't say), then Cancel.
void draw_cal_slot(unsigned preset, unsigned focus, const cal_slot_t *slots);
int cal_slot_row_at(int x, int y);                      // the row under a touch, or -1
// `unsaved`: the calibration in use isn't from a slot, so Cancel can't bring it back (said before measuring).
void draw_cal_step(unsigned range, unsigned preset, standard_t standard, cal_verdict_t verdict, unsigned focus,
                   bool unsaved);
// 0 Measure, 1 Cancel, or -1; on THRU 0 Measure, 1 Skip, 2 Cancel.
int cal_step_button_at(int x, int y, bool thru);
void draw_cal_done(unsigned range, unsigned preset, unsigned slot, bool saved);
bool cal_done_button_at(int x, int y);                  // OK

// A line of text on a chart screen, so an update redraws only the lines that changed.
typedef struct { char text[32]; int16_t x, y; color_t color; const font_t *font; } tune_slot_t;

// Charts. The SWR graph: the band from CHART_LEFT to CHART_RIGHT (the sweep's margins aren't drawn), SWR 1 (CHART_BOTTOM) to the scale's top
// (CHART_TOP), higher clipped at the top. The Smith chart: a circle of SMITH_R around SMITH_X, SMITH_Y,
// inductive up.
#define CHART_LEFT 30
#define CHART_RIGHT 236
#define CHART_TOP 104
#define CHART_BOTTOM 226
#define SMITH_X 120
#define SMITH_Y 178
#define SMITH_R 72
int chart_band_x(unsigned preset, uint32_t hz);  // outside the band: held at its edge
// A tap at x, y on or near the SWR graph (8 px around it): the frequency there, from..to (the graph's span),
// held at the ends. False: not on the graph.
bool chart_tap_hz(int x, int y, uint32_t from, uint32_t to, uint32_t *hz);
int chart_swr_y(float swr, unsigned top);                    // -1 for not a number
bool chart_smith_point(const float gamma[2], int *x, int *y);  // outside the circle: on its edge; false: NaN

// What a chart screen shows: text slots (name, restricted, "Best SWR at ...", the value
// big, which way to trim and how much, the cursor), the trace's points (255: none), the cursor and the
// scale. The focus: 0 the cursor, 1 Back, 2 the switch.
// Slot 7: the 2:1 bandwidth in words, between the SWR graph's edge labels; span_x0..span_x1 its bar under
// the graph (0: none).
#define CHART_SLOTS 8
#define CHART_NONE 255
typedef struct {
  tune_slot_t slot[CHART_SLOTS];
  uint8_t x[TUNE_POINTS], y[TUNE_POINTS];
  uint8_t count, cursor, top, focus, preset, antenna, span_x0, span_x1;
  bool smith, any;     // any: Home's chart over any range (no band, no antenna type)
  uint32_t from, to;   // what the SWR graph spans, Hz
} chart_view_t;
enum { CHART_FOCUS_CURSOR, CHART_FOCUS_BACK, CHART_FOCUS_SWITCH, CHART_FOCUS_TYPE, CHART_FOCUS_FIELD };

void chart_view(const ui_state_t *ui, chart_view_t *out);
void draw_chart_view(const chart_view_t *before, const chart_view_t *now);  // before NULL: the whole screen
void draw_chart(const ui_state_t *ui);                                       // the whole screen
void draw_chart_update(const ui_state_t *ui, chart_view_t *shown, bool on_lcd);  // on_lcd false: the whole screen
int chart_button_at(int x, int y);  // CHART_FOCUS_BACK, _SWITCH, _TYPE or _FIELD, or -1

// The Field view (user 2026-12-19): the whole screen green, yellow or red (tune.h swr_zone) for the SWR at the
// Chart's cursor, the SWR big in the middle, GOOD, CLOSE or HIGH under it, the band and frequency at the top.
// An update repaints the whole screen only when the color changes, else only the lines that did.
typedef struct { uint8_t zone; char value[8], word[16], where[32]; } field_view_t;
void draw_field(const ui_state_t *ui);                                         // the whole screen
void draw_field_update(const ui_state_t *ui, field_view_t *shown, bool on_lcd);  // on_lcd false: the whole screen

// Antenna Check. Each row is kept as a few bytes, not text (RAM is short): a row redraws when they change.
enum { CHECK_ROW_WAITING, CHECK_ROW_SWEEPING, CHECK_ROW_DONE };
typedef struct { uint8_t state, dip, focused; uint16_t hundredths; } check_row_view_t;  // hundredths: of SWR
typedef struct {
  check_row_view_t row[CHECK_BANDS_MAX];
  uint8_t set, count, focus;
} check_view_t;
void check_view(const ui_state_t *ui, check_view_t *out);
void draw_check_view(const check_view_t *before, const check_view_t *now);  // before NULL: the whole screen
void draw_check(const ui_state_t *ui);
void draw_check_update(const ui_state_t *ui, check_view_t *shown, bool on_lcd);  // as draw_chart_update
int check_touch_at(unsigned count, int x, int y);  // a row, or CHECK_FOCUS_BACK/_AGAIN(count), or -1

// A test's setup: up to three options turned knob style, what to connect, Back and Start.
enum { SETUP_FOCUS_FIRST, SETUP_FOCUS_SECOND, SETUP_FOCUS_THIRD, SETUP_FOCUS_BACK, SETUP_FOCUS_START };
// Home's charts' setup: rows Start, Stop, Step (sweep.h's SWEEP_START ...), then these buttons.
enum { SWEEP_FOCUS_BACK = 3, SWEEP_FOCUS_CHART = 4 };
// A row or SWEEP_FOCUS_, or -1; by: -1 on a row's -, 1 its +, SWEEP_TAP_VALUE its value, else 0 (its label).
#define SWEEP_TAP_VALUE 2
int sweep_setup_touch_at(int x, int y, int *by);
// The number pad for Start or Stop (ui->pad_for): 12 keys in KEYPAD_CHARS's order, then Cancel and OK.
#define KEYPAD_CHARS "789456123.0<"  // for sweep_pad_key; '<' is drawn "Del"
#define KEYPAD_CANCEL 12
#define KEYPAD_OK 13
void draw_keypad(const ui_state_t *ui);
int keypad_key_at(int x, int y);  // the key under a touch, or -1
void draw_sweep_setup(const ui_state_t *ui);
int setup_touch_at(int x, int y);  // a SETUP_FOCUS_ (an option row by where it is), or -1

// Test balun: the setup (what, and for the transformer the ratio and resistor), then the live result.
void draw_transformer_setup(const ui_state_t *ui);
enum { TRANSFORMER_WAITING, TRANSFORMER_READ, TRANSFORMER_NOTHING };
typedef struct {
  uint16_t swr[TRANSFORMER_BANDS];
  int16_t value[TRANSFORMER_BANDS];  // choke, loss: transformer_t's
  uint8_t grade[TRANSFORMER_BANDS];
  uint8_t what, ratio, resistor, state, good;  // state: TRANSFORMER_WAITING...; good: bands at SWR 2 or under
                                               // (choke: good or better; loss: the band with the most, or 255)
  bool thru;
} transformer_view_t;
void transformer_view(const ui_state_t *ui, transformer_view_t *out);
void draw_transformer_view(const transformer_view_t *before, const transformer_view_t *now);  // before NULL: all
void draw_transformer(const ui_state_t *ui);
void draw_transformer_update(const ui_state_t *ui, transformer_view_t *shown, bool on_lcd);  // as draw_chart_update
bool transformer_back_at(int x, int y);  // a result's Back button (the transformer's and the cable's)

// The cable check: the setup (the coax, the longest cable), then the live result.
void draw_cable_setup(const ui_state_t *ui);
// The result: the length view, or the echo view (distance to fault); Back and the switch between them.
enum { CABLE_FOCUS_BACK, CABLE_FOCUS_SWITCH };
typedef struct {
  uint32_t length_mm;
  uint16_t loss[4];
  uint8_t coax, longest, end, rough, swept, focus;
} cable_view_t;
enum { ECHO_SWEEPING, ECHO_READ, ECHO_NO_READING };
typedef struct {
  uint8_t plot[ECHO_COLUMNS];
  echo_t echo[ECHO_MOST];
  uint8_t echoes, coax, longest, state, focus;
} echo_view_t;
typedef struct {  // what's on the LCD: one view or the other
  bool echoes;
  union { cable_view_t length; echo_view_t echo; } view;
} cable_shown_t;
void draw_cable(const ui_state_t *ui);
void draw_cable_update(const ui_state_t *ui, cable_shown_t *shown, bool on_lcd);  // as draw_chart_update
int cable_button_at(int x, int y);  // CABLE_FOCUS_BACK or _SWITCH, or -1

// Redrawing the same screen, still on the LCD (firmware/input.c knows): repaint only what changed since it
// was last drawn, never blanking the whole screen first (that flashes). Off: draw it whole. The list, Home's
// and the check's menus and the setups take it; other screens always draw whole.
void screens_keep(bool keep);

// Matchet's version on Home's title line (user 2026-12-17). The release build passes it, a beta shortened
// (make MATCHET_VERSION=0.1.2, or 0.2.0b3 for 0.2.0-beta.3); any other build says dev.
#ifndef MATCHET_VERSION
#define MATCHET_VERSION "dev"
#endif
#define MATCHET_VERSION_MAX 10  // 88.88.88b8, the widest: it still ends left of the battery (test_sim.c)
_Static_assert(sizeof MATCHET_VERSION - 1 <= MATCHET_VERSION_MAX, "MATCHET_VERSION is too long for Home's title line");
// The battery draws, and clears, only from here right: the title line's left part is the title's.
#define BATTERY_LEFT 158

// Home's battery (NanoVNA-D's plot.c levels): tenths of a volt as shown, -1 for no reading; and whether two
// readings look the same on the screen (the firmware redraws only when they don't).
int battery_tenths(int16_t mv);
int battery_percent(int16_t mv);  // ~25% steps on NanoVNA-D's 3.2-4.1 V scale; -1: no reading
bool battery_looks_same(int16_t a, int16_t b);
void draw_battery(int16_t mv);  // Home's title line

// The power-on screen: Matchet's icon, drawn from its shapes (packaging/icon.svg, 824 px body to 160), and
// its name.
#define SPLASH_ICON_Y 60
#define SPLASH_DOT_X 120  // the match: icon.svg's 512, 660
#define SPLASH_DOT_Y 168
void draw_splash(void);
void format_mhz(char *out, size_t size, uint32_t hz);  // 6785500 is "6.7855", 108000000 is "108"

void draw_message(const char *header, const char *text);  // either may be NULL; cut to fit the screen
void draw_dfu(void);                                         // shown before the NanoVNA enters DFU mode

#endif
