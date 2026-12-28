/*
 * board/PumpMon.h - test stage S7 step 7.3: the charge-pump rail CHR_PMP_VCC on the MCU's own ADC.
 *
 * CHR_PMP_VMON (PC5 = ADC_IN15) = CHR_PMP_VCC x 10 k / 110 k. ADC1, 12 bit, VREFP on +2.5_VREF (netlist), so
 * full scale is 2.5 V at the pin, 27.5 V on the rail. ADCCLK = HCLK / CFG_PUMP_ADCPRE_DIV = 50 MHz, 239.5-cycle sample.
 * Two conversions of every CFG_CHIP_T_EVERY read the chip's temperature sensor instead: the board's own draw moves with it.
 * begin() powers ADC1 up; task() runs the RM calibration (RSTCAL, then CAL), then software-started
 * conversions back to back, each step checked once per pass. Never waits.
 * RM 11.2.2, 11.3; docs/bringup/S7-firmware-notes.md.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Ladder.h"

class PumpMon {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    /** CHR_PMP_VCC in mV, if a reading is no older than maxAgeMs. sat = the ADC is at full scale. */
    static bool mv(uint32_t &mv, bool &sat, uint32_t maxAgeMs);
    static uint32_t atMs();    /* when that reading was measured, not when it was picked up */
    static uint32_t outThen(); /* OUT+ in mV at that moment, 0 none: only the two of one moment may be compared */
    static bool chipMilliC(int32_t &mc);   /* chip temperature, 0.001 C, mean of CFG_CHIP_T_N: for changes, up to 12 C off */
    static uint32_t minMv();   /* lowest reading since the last call */
};
