/* The transformer test (Radio repo, matchet/docs/plans/handheld-ui.md, Transformer test criteria): an unun or
 * voltage balun with a resistor on its output, as the app's balun.py does it. */
#ifndef MATCHET_TRANSFORMER_H
#define MATCHET_TRANSFORMER_H

#include <stdbool.h>
#include <stdint.h>

#define TRANSFORMER_START 1800000u  // the app's sweep: 160 m to 6 m in one, 0.522 MHz between points
#define TRANSFORMER_STOP 54000000u
#define TRANSFORMER_RATIOS 4
#define TRANSFORMER_SWR_NONE 0        // ui_state_t.transformer.swr: no reading
#define TRANSFORMER_SWR_OVER 65535u   // over 10 (shown as ">10")

unsigned transformer_ratio(unsigned ratio);              // 1, 4, 9, 49 for ratio 0-3
const char *transformer_ratio_name(unsigned ratio);      // "1:1" ...
unsigned transformer_resistors(unsigned ratio);          // how many resistor values it offers
unsigned transformer_resistor(unsigned ratio, unsigned i);  // ohms; i 0 is the ideal 50 x ratio
float transformer_ideal_swr(unsigned n, unsigned ohms);  // what a perfect n:1 reads with that resistor
const char *transformer_band(unsigned b);                // "160m" ... "6m", TRANSFORMER_BANDS of them

// The sweep point nearest band b's middle, for a TRANSFORMER_START..STOP sweep of `count` points; `count`
// when there's none (the choke and loss tests read the same points).
unsigned transformer_point(unsigned b, unsigned count);

// Each band's SWR (hundredths, or TRANSFORMER_SWR_NONE/_OVER) at the sweep point nearest its middle, and
// whether every point is over 10 (nothing on the output).
void transformer_read(const float (*gamma)[2], unsigned count, uint16_t *swr, bool *nothing);

#endif
