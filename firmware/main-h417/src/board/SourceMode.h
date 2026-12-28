/*
 * board/SourceMode.h - battery emulation and sequence run: a set voltage that moves by itself (SOUR:BATT, SOUR:SEQ).
 *
 * Both only move the setpoint, through Setpoints::modeSet. The ramp (up 0.7 V/ms, down 21 mV/ms), the current limit, OVP, the short
 * guard, the power limit and the ceilings of OutputSeq act as on a fixed voltage. Output off, by hand or by a
 * protection, ends a sequence. A battery waits then and keeps its charge, as one with nothing on it (owner 12-27): OUTP ON goes on.
 * A set voltage from anywhere else ends a battery, the output takes it. One at a time.
 * Started with the output off they wait: the battery's voltage is what OUTP ON comes up with, a sequence begins at K1 closed.
 * Stopped by hand the output stays on at the voltage it has (and the limit of the step). A sequence ends with the output off.
 *
 * Battery: task() takes every current sample since the last step from Acq, about once a CFG_BATT_STEP_US (BattLogic.h).
 * Sequence: the ramp interrupt works out each CFG_SEQ_TICK_US (SeqLogic.h); task() only watches the stop current and the end.
 * Board/Sense does not correct while one runs: the voltage is the calibrated DAC's, remote sense is not used.
 */
#pragma once

#include <stdint.h>

#include "board/BattLogic.h"

namespace SourceMode {

void        task();
bool        active();
bool        sequence();         /* ... and it is a sequence */
bool        needsAcq();         /* the sample stream must stay on */
uint32_t    topMv();
bool        startAt(uint32_t &mv, uint32_t &ua);   /* a sequence waits for the output: what it must come on with */            /* the most the active one can set, 0 = none is active */
uint32_t    topUa();
uint32_t    stepUa();           /* the current limit of the running step, 0 = none runs */
void        stop();             /* ends either one, the output is left alone: *RST, a restart, OUTP OFF for a sequence */
void        newVoltage();       /* ends a battery: a fixed voltage is set */

/* Battery. nullptr = done, else why not. While it is on the charge, the speed and what to do at empty can change. */
enum class Batt : uint8_t { Off, On, Paused, Empty };
BattLogic::Pack &pack();        /* the settings; the caller checks battOn() before it writes */
bool        battOn();
bool        battWaits();        /* ... and the output is off: nothing is counted */
void        battHold(bool hold);   /* at empty: hold the voltage, else output off */
bool        battHolds();
const char *battCharge(uint32_t soc);   /* % x 1e6 */
const char *battState(Batt s);
struct BattInfo {
    Batt     state;
    uint32_t soc, usedUah, openUv, setUv, dropUv;   /* dropUv: the largest since the last call with take */
};
void        battInfo(BattInfo &i, bool take);
uint32_t    battStart();   /* the charge last given to start from, % x 1e6 */

/* Sequence */
struct SeqStep {
    uint8_t  shape;             /* SeqLogic::Shape */
    uint32_t uv, ua, ramp, hold, stopUa;   /* ramp, hold: CFG_SEQ_TICK_US */
};
const char *seqClear();
const char *seqAdd(const SeqStep &s);
bool        seqGet(uint16_t n, SeqStep &s);      /* from 0 */
uint32_t    seqRepeats();
const char *seqRepeat(uint32_t n);
const char *seqRun(bool on);
struct SeqInfo {
    uint8_t  state;             /* 0 off, 1 runs, 2 waits for the output */
    uint16_t step, steps;       /* step from 1, 0 = none yet */
    uint32_t rep, sec, sub;     /* rep from 1; sub: CFG_SEQ_TICK_US */
};
void        seqInfo(SeqInfo &i);

}  // namespace SourceMode
