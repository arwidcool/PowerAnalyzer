/*
 * board/CapModel.h - the output capacitor's own current (board/CapLogic.h), from OUT+ and the current as they are sampled.
 * Values from the calibration ('cal terms'), off without them. Taken off MEAS and the display, never off the raw stream,
 * the limits or the protection: those act on the current that really flows.
 */
#pragma once

#include <stdint.h>

#include "board/Acq.h"

namespace CapModel {

struct Mark {
    int64_t  q, dut;   /* charge so far: capacitor, DUT */
    uint32_t us, ramp;
};

inline uint8_t g_showDead = 0u;   /* 'cal dead 1': show the relay-open reading (bench check of the live zero) */
inline uint8_t g_learn = 1u;   /* 'cal learn 0': the live zero stops learning (calibration sweeps), not saved */
void     task();
void     show();   /* 'cal terms' */
void     userZero();   /* 'cal uz', the Zero button: what is shown now becomes 0 at once (the running mean of the last 2 s goes into the live zero) */
bool     outUvNow(uint32_t &uv);   /* OUT+ of the last step (fast ADC), uV: the voltage the zero is learned at; false if stale */
void     mark(Mark &m);
int32_t  clean(const Mark &m, int32_t na, bool floor);   /* the DUT's share of a mean of na since the mark */
int32_t  cleanNow(int32_t na, bool floor);               /* ... of the newest reading */
uint32_t outUv(const Acq::Sum &s);                       /* OUT+ from IN3 samples, before the fast-reading table */
int32_t  currentNa(const Acq::Sum (&s)[4], uint32_t uvOut, bool &floor);   /* each range with its share of the samples; OUT+ in uV */

}  // namespace CapModel
