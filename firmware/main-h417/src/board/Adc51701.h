/*
 * board/Adc51701.h - the fast ADC (TPC51701, 16 bit, 8 channels) on the shared SPI2 bus, single reads.
 *
 * IN0 INA_IN_HIGH, IN1 INA_IN_MID, IN2 INA_IN_LOW, IN3 LDO_VOLT (OUT+_BUF x 0.153976), IN4 PSU_VMON (24 V x 0.0833),
 * IN5-IN7 on GND. Full scale +2.5_VREF (REFIN, internal buffer), unipolar.
 * ADC_CONVERSION (CNV) idles high. One 32-bit frame (SPI mode 0): CNV low, 16 data bits of the last conversion,
 * then its 14-bit CFG read back; the new CFG goes in on the first 14 clocks; CNV high at the end starts the next
 * conversion. A CFG write applies two frames later, so a read sends frames until the read-back CFG names the
 * channel asked for. Never waits: one frame per task() pass, CFG_ADC_TCYC_US after the last CNV rise.
 * Hardware-timed scans (TIM9_CH3 on CNV, DMA) are F14, board/Acq. While Acq owns the converter, read() and busy()
 * go to Acq (served from the stream) and task() sends no frames.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace Adc51701 {

/** Runs in task() context. ok = the read-back CFG matched. */
typedef void (*DoneFn)(bool ok, uint8_t ch, uint16_t code, void *ctx);

Ladder::Status begin();                       /* WAIT until one IN4 read with a matching CFG read-back */
Ladder::Status verify(char *detail, size_t n);
void           task();

bool read(uint8_t ch, DoneFn done, void *ctx);   /* false = busy or down */
bool busy();
bool up();
bool idle();                                     /* no read active, no frame in flight: Acq may take the bus */
void rearm();                                    /* Acq stopped: CNV just rose, wait one conversion */

uint32_t uvOf(uint16_t code);                    /* microvolts at the pin */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Adc51701
