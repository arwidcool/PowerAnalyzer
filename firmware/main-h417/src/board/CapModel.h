/*
 * board/CapModel.h - the output capacitor's own current (board/CapLogic.h), from OUT+ and the current as they are sampled.
 * Values from the calibration ('cal terms'), off without them. Taken off MEAS and the display, never off the raw stream,
 * the limits or the protection: those act on the current that really flows.
 */
#pragma once

#include <stdint.h>

#include "board/Acq.h"
#include "board/CapRead.h"
#include "board/StreamCorr.h"

struct SharedUi;

namespace CapModel {

/* HARD RULE (owner 12-22): a reading is the mean of its own raw samples less the zero and the capacitor over the same time.
 * mark() at both ends, ready() on every pass until true (4 ms after the end), then clean(). */
using Mark = CapRead::Mark;
constexpr int32_t kNone = CapRead::kNone;   /* a setpoint move took the whole reading: no DUT current in it */

inline uint8_t g_showDead = 0u;   /* 'cal dead 1': show the relay-open reading (bench check of the live zero) */
inline uint8_t g_learn = 1u;   /* 'cal learn 0': the live zero stops learning (calibration sweeps), not saved */
void     task();
void     show();   /* 'cal terms' */
bool     userZero();   /* 'cal uz', the Zero button: the true current of now, up to the last 2 s, becomes the reference (Cal::refSet). false: over CFG_UZ_MAX_NA */
int32_t  gives();   /* nA: what the capacitor gives through the shunt in this step */
bool     outUvNow(uint32_t &uv);   /* OUT+ of the last step (fast ADC), uV: the voltage the zero is learned at; false if stale */
void     mark(Mark &m);
bool     ready(Mark &m);
bool     quick(uint32_t us);                              /* so short, and OUT+ at rest: no need for the marks */
int32_t  clean(const Mark &a, const Mark &b, int32_t na);   /* the DUT's share of na, the mean between the marks, or kNone */
int32_t  cleanNow(int32_t na);                            /* ... of the newest samples, or kNone */
int64_t  shown(const Mark &a, const Mark &b, int64_t na);   /* the same for any current, over kWide too */
int64_t  shownNow(int64_t na);
void     userZeroOff();                                   /* the reference is gone, the true current is back */
uint32_t outUv(const Acq::Sum &s);                       /* OUT+ from IN3 samples, before the fast-reading table */
constexpr int64_t kWide = 2100000000;   /* nA: over this the capacitor is nothing beside it, and clean() has no room */
int64_t  currentNaWide(const Acq::Sum (&s)[4], uint32_t uvOut, bool &floor);   /* currentNa stops at 2.147 A */
int32_t  currentNa(const Acq::Sum (&s)[4], uint32_t uvOut, bool &floor);   /* each range with its share of the samples; OUT+ in uV */

/* The correction for the stream frame that starts at sample first, number seq: header fields corrNa and g24. */
StreamCorr::Got streamCorr(uint32_t first, uint32_t seq, uint32_t done, int32_t &corrNa, int32_t &g24, uint8_t &marks, StreamCorr::Ends &ends, int32_t &ref);
StreamCorr::Got frameCorr(uint32_t first, uint32_t done, int32_t &corrNa, uint8_t &marks, int32_t &capNf);   /* the same without the reference, and C */
/* ref: the user's reference in corrNa, kept by each stream, kNone at its start. It changes only in the frame that tells it
 * (RefUa, every 33 ms), so the PC never pairs corrNa with an older one. Relay open: gone at once. */

/* The front panel's readings: CFG_UI_READ_MS after CFG_UI_READ_MS, no gap, each the mean of all its samples, cleaned as MEAS
 * is. Lowest and highest: the 1 ms steps outside a setpoint move. */
struct Window {
    int64_t  na, naLo, naHi;       /* valid without none */
    int64_t  nw, nwLo, nwHi;
    uint32_t us, uv, uvLo, uvHi;   /* uv: before the fast-reading table; the others and the power: with off on it */
    bool     none;
};
bool takeWindow(Window &w);      /* true once per window, 4 ms after its end */
void stepsTo(SharedUi *ui);      /* every 1 ms step also goes into its ring, for the graph */
void windowOff(int32_t uv);      /* shown voltage less uv, for the next window */

}  // namespace CapModel
