/*
 * board/Ads1115.h - the slow voltage ADC on I2C4 (address 0x48), conversion ready on RDY_AD (PA9).
 *
 * AIN0 SENSE_DIV (SENSE+_BUF / 8), AIN1 OUT_DIV (OUT+_BUF / 8), AIN2 SENSE- through 4.7 k, AIN3 +2.5_VREF.
 * Single-shot, 860 SPS, one channel at a time: write Config (starts the conversion), RDY_AD falls at the end
 * (EXTI interrupt), read Conversion. Never waits: task() moves the scan on one step per pass.
 * Boot: Lo_thresh 0x0000 / Hi_thresh 0x8000 turn ALERT/RDY into the ready pin, both read back.
 * Each tap has 100 nF: a reading is valid CFG_ADS_SETTLE_MS after the voltage on it changed.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace Ads1115 {

/** Runs in task() context. ok = every channel in the mask converted and read. */
typedef void (*ScanFn)(bool ok, void *ctx);

Ladder::Status begin();                       /* WAIT until the threshold registers are read back */
Ladder::Status verify(char *detail, size_t n);
void           task();

/** Converts the channels in mask (bit n = AINn), lowest first. false = busy or down. */
bool scan(uint8_t mask, ScanFn done, void *ctx);
bool busy();

/** S13: AIN0 in continuous mode, one RDY_AD edge per sample (128 SPS), read in task(). A scan() stops it,
 *  runs, and the stream restarts by itself. Samples land in uv(0) / ageMs(0). Off at boot. */
bool     streamStart();
void     streamStop();
bool     streaming();       /* running, not paused by a scan */
uint32_t streamCount();
uint32_t streamLost();      /* RDY_AD silent for CFG_ADS_STREAM_TIMEOUT_MS: stream dropped */
bool up();

int32_t  uv(uint8_t ch);      /* last reading at the pin, microvolts, through the S14 calibration */
int32_t  rawUv(uint8_t ch);   /* the same, uncalibrated */
uint32_t ageMs(uint8_t ch);   /* since that reading */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Ads1115
