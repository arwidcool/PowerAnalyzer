/*
 * board/OutCurrent.h - test stage S7 step 7.10: the output current, for the 'pump 0' guard.
 *
 * TPC51701 IN2 = net INA_IN_LOW = the 20 mR shunt (CURRENT-SPEC 3: the INA net names track gain, so they read
 * backwards). The 20 mR is never bypassed: it carries the whole output current in every range.
 * I = (V - INA_REF 50.08 mV) / 0.4 V/A, uncalibrated; under the pedestal reads 0.
 * task() takes every stream sample each pass. Stream off: one IN2 read every CFG_IOUT_PERIOD_MS. It runs after Ovp::task(),
 * so an OVP sample that is due always goes first. Never waits.
 * S12: while the acquisition runs, the current is the mean of its current samples since the last pass (the
 * channel of the range in force: IN0 low, IN1 mid, IN2 high), at the same rate, and it feeds the fold guard.
 */
#pragma once

#include <stdint.h>

class OutCurrent {
public:
    static void task();

    /** Output current in mA, if a reading is no older than maxAgeMs. */
    static bool inLow();   /* the low range is in force */
    static uint8_t range();   /* in force: 0 low, 1 mid, 2 high */
    static bool avgMa(uint32_t &ma, uint32_t maxAgeMs);   /* 4 ms mean */
    static bool showUa(uint32_t &ua, uint16_t &nano, uint32_t maxAgeMs);   /* 33 ms mean, for the display */
    static bool ma(uint32_t &ma, uint32_t maxAgeMs);
    static void limits(uint32_t &n, uint64_t &us);   /* the current limit had the output: times and how long, since power-up */
    static uint32_t ua(uint32_t &seq);   /* F20: last reading from the stream, uA; seq changes with every one */
};
