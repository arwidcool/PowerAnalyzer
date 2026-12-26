/*
 * board_faults.h - runtime fault codes 32..63.
 *
 * Codes 0..31 are ladder rungs (src/v5f/Ladder.cpp). APPEND ONLY - a code number is permanent once logged.
 */
#pragma once

#include <stdint.h>

#include "system/Fault.h"

enum FaultCode : uint8_t {
    FAULT_V5F_LOST = 32,   /* V5F heartbeat stopped; arg = seconds since the last beat */
    FAULT_OVP      = 33,   /* OVP window tripped: EN_COS low, K1 open; arg = OUT+ mV (setpoint mV if refused) */
    FAULT_SELFTEST = 34,   /* SENSE_DIV and OUT_DIV disagree with the cal switch closed; arg = difference, mV at OUT+ */
    FAULT_ILIM_TRIP   = 35,   /* F21: current over the limit by the margin for CFG_ILIM_TRIP_MS; arg = mA */
    FAULT_SUPPLY_DROP = 36,   /* 24 V input or buck power good lost with the buck on; arg = input mV (0 = unknown) */
    FAULT_V3F_LOST    = 37,   /* display core beat stopped for CFG_V3F_LOST_MS; arg = its last beat, low 16 bits */
    FAULT_FONTS       = 38,   /* no fonts from the SD card: display shows the fault colour; arg = FontPack::Status */
    FAULT_SPI2        = 39,   /* SPI2 transfer stalled past CFG_SPI2_RETRIES restarts (ADC, VSET, ISET); arg 1 overrun, 2 late */
    FAULT_DISCHARGE   = 40,   /* S11: discharge pulse hit CFG_DISCHARGE_MAX_MS; arg = SENSE+ mV at the end (0 = no reading) */
    FAULT_ACQ         = 41,   /* S12 acquisition: arg 1 slip, 2 SPI overrun, 3 DMA error, 4 reader overrun, 5 pause, 6 probe, 7 gap, 8 no samples */
    /* S13 */
    FAULT_SENSE       = 42,   /* remote sense fell back to local: arg 1 leads off or drop over max, 2 ADS stream lost, 3 pin at full scale */
    FAULT_RAILS       = 43,   /* S15 rail monitor: arg 1 PA6 ADC down, 2 PA6 and TPC51701 IN4 disagree (arg2 mV in 'rails') */
    /* S17/S18: codes 50-51 */
    FAULT_PANEL       = 50,   /* S17 panel link lost after it was up; arg = seconds without a frame */
    FAULT_TRIG        = 51,   /* S18 trigger capture lost edges (TIM10 CH4 overcapture); arg = count */
    FAULT_HSE_LOST    = 52,   /* F28: HSE ready flag dropped at run time: every clock is off; output safe; arg = seconds up */
    FAULT_ETH         = 53,   /* Ethernet stopped: arg 1 the PHY does not answer, 2 DMA bus error */
    FAULT_PANEL_UPD   = 55,   /* panel update failed or was cut: the panel waits in its loader; arg = step << 8 | answer status (0xFF none) */
    FAULT_PUMP        = 54,   /* charge pump voltage lost with the output on: output off; arg = CHR_PMP_VCC mV (0 = no reading) */
    FAULT_DISTURBED   = 56,   /* about 6.8 kHz on every ADC pin: LOW reads wrong until a power cycle (board/DisturbLogic.h); arg = OUT+ pin, uV rms */
    FAULT_WATCHDOG    = 59,   /* output off by board/Watchdog; arg 1 main loop held, 2 power limit without readings, 3 watchdog restart, 4 restart after a crash, 5 lock-up */
    FAULT_LOGIC       = 57,   /* logic lines in the stream started again: arg 1 samples missed, 2 DMA error, 3 out of step */
    FAULT_LIMIT_OFF   = 58,   /* "At the limit: Turn off": at the current limit for the set delay, output off; arg = mA */
    /* S15-PD: 42-45 belong to other agents (merge order) */
    FAULT_PD_REFUSED  = 46,   /* S15 USB-C source has no 21 or 20 V at 3 A: vSafe5V only, output blocked on USB; arg = reason (UsbPd kWhy) */
    FAULT_PD_LOST     = 47,   /* S15 contract gone with the output on from USB-C: output off; arg = reason */
    /* S15-PD end */
    /* S14 (42 and 43 belong to the S13 agent) */
    FAULT_CAL         = 44,   /* S14: calibration not loaded, defaults in use; arg 1 bad CRC, 2 EEPROM I/O, 4 save failed, 9 auto-zero too far off */
    FAULT_SETTINGS    = 45,   /* S14: settings not loaded, defaults in use; arg 1 bad CRC, 2 EEPROM I/O */
    /* S16 USB 3.0: codes 48-49 */
    FAULT_USB         = 48,   /* S16: arg 1 PLL not locked, 2 FIFO overflow, 3 SETUP lost */
    FAULT_USB_LINK    = 49,   /* S16: SuperSpeed link did not train; arg = restarts */
};

/** A code's declared severity - the single source of truth, so a raise() site does not repeat it. */
Fault::Sev faultRuntimeSeverity(uint8_t code);
