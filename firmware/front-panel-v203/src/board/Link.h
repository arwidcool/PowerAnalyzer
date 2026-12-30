/*
 * board/Link.h - the H417 link on USART1, 1 Mbaud (FIRMWARE-LIST items 16 and 18).
 *
 * RX: DMA ch5 into a circular buffer; the half, full and line-idle interrupts parse each piece the moment it lands
 * and act on whole frames there. TX: frames queue in a ring, DMA ch4 sends them, its complete interrupt starts the
 * next. TX_TO_BOARD stays a low GPIO until the first good H417 frame and goes back to low when the link is lost (3 s).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Link {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();

    static bool up();
    /** A firmware update of either board runs: no key counts, a power cut would hit the flash. Ends by itself after CFG_LINK_UPDATE_MS. */
    static bool programming();
    /** HELLO on our own: the H417 answers with its state and every setting. */
    static void replay();
    /** The clock changed (Clock::task). */
    static void retune();
    /** Event frames to the H417; dropped while the link is down. */
    static void key(uint8_t id, uint8_t kind);
    static void enc(int32_t detents);
    static void power(uint8_t kind);

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
