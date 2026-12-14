/* Shared between Matchet's firmware files (input.c, shim.c). */
#ifndef MATCHET_FIRMWARE_H
#define MATCHET_FIRMWARE_H

void matchet_request_redraw(void);  // draw Matchet's screen again at the next draw_all
void matchet_sweep_done(void);      // a sweep finished: Tune Mode takes its readings

#endif
