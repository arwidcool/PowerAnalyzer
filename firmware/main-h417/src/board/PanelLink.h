/*
 * board/PanelLink.h - S17: the link to the front-panel V203 (USART2, PA2 TX / PA3 RX, 1 Mbaud). DATA/PANEL_LINK.md.
 *
 * RX: DMA2 ch3 fills a circular ring; the idle-line interrupt only marks "a frame ended". task() parses frames
 * (A5, len, type, payload, CRC16) from the ring. TX: one frame at a time on DMA2 ch2, built by task() from pending
 * flags, never queued bytes. Key, encoder and power-key events go to V3F through g_mailbox.keys.
 * Nothing waits. The panel stays optional: no panel = link down, the instrument works.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace PanelLink {

Ladder::Status begin();
Ladder::Status verify(char *detail, size_t n);
void           task();

bool up();   /* the panel answered our HELLO and is still talking */

/** Panel RTC as Unix seconds, from the last sync plus millis(). false = never synced. */
bool epochNow(uint32_t &epoch);
/** Set the panel RTC (from the PC later); the panel's answer re-syncs epochNow(). */
void setEpoch(uint32_t epoch);
void setBacklight(uint8_t percent);
void setLed(uint8_t idx, uint8_t mode, uint8_t colour);

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace PanelLink
