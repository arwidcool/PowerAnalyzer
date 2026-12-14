/*
 * board/Logic.h - S18: the 8-channel logic port (TXS0108 level translator) and the trigger port (SN74LVC1T45).
 *
 * Logic: OE_LL (PC0) switches the translator on; the eight IO pins are plain MCU inputs (IO0..IO7 on PE11-14, PC1,
 * PB10, PA0, PA1). read() takes one snapshot of the four ports. Sampling them with the acquisition by DMA is written up
 * in reports/S17-S18-panel-logic-report.md, not built. OE_BUF (PF12) is the display buffer enable: V3F owns it, this
 * module only reads it.
 *
 * Trigger: PF7 is TIM10 CH4 (AF9). TIM10 counts the acquisition periods (board/Acq, read only), so every timestamp is
 * an acquisition frame number since 'acq start'. In: input capture, each edge written to a DMA2 ch4 ring. Out: output
 * compare toggles at start and end of the pulse, DMA2 ch4 rewrites the compare value between the two. TRIG_DIR (PC2)
 * high = connector to MCU, low = MCU to connector. Both need the acquisition running (the timebase).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace Logic {

Ladder::Status begin();
Ladder::Status verify(char *detail, size_t n);
void           task();

uint8_t read();             /* IO7..IO0, one snapshot */
void    enable(bool on);    /* OE_LL */
bool    enabled();

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Logic
