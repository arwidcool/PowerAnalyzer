/*
 * board/CurCal.h - Calibrate current (SENS:CURR:CAL): what LOW, MID and HIGH read with no current, at every voltage of the zero
 * table. Nothing may be connected. Relay open first: the zero sweep. Then relay closed, up to 15 V:
 * MID and HIGH against LOW. Nothing is changed in the table until the end; then it is saved. The output is off after it.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

namespace CurCal {

enum class St : uint8_t { Idle, Run, Done, Load, Stopped };   /* SENS:CURR:CAL:STAT? */

struct Now {
    St       st;
    uint8_t  part;       /* 0 relay open, 1 relay closed, 2 save */
    uint8_t  pct;
    uint16_t leftS;
    int32_t  offNa[3];   /* the most a range was off before */
    int32_t  loadNa;     /* what flowed at the output */
};

const char *start(bool keep = true);   /* nullptr = runs, else why not. keep: saved at its end */
void        halt();      /* ends it */
void        stop();      /* ... or the guided calibration */
bool        runs();
bool        fits();      /* the limits of the user leave room for it */
bool        busy();      /* this or the guided calibration has the output */
extern int32_t g_room[2u * CFG_CAL_ZL_MAX];   /* its table: free while it does not run */
bool        posts();     /* the relay is closed for it: the board's own voltage limit counts */
void        now(Now &n);
void        see(uint8_t r, int32_t na);   /* CapModel: a 1 ms reading, as shown without a zero */
void        task();

/* The straight line through the errors round a voltage: the ripple of HIGH stays out. Points at 3.26 to 3.36 V are not used, and
 * none from the other side of them */
int32_t smooth(const uint16_t *mv, const int32_t *na, uint16_t n, uint32_t at);

}  // namespace CurCal
