/*
 * board/Buzzer.h - the magnetic buzzer on TIM2 CH3 (FIRMWARE-LIST item 10). TIM2 is the buzzer's alone (owner 12-20).
 *
 * Passive transducer, 2.7 kHz resonance, driven through a FET from +5V. Notes are synthesised by the hardware: TIM2
 * runs PWM on CH3 and its CC4 request fires a DMA burst (ch7) every period that loads the next period length (pitch)
 * and CH3 compare (volume, as duty) from a circular buffer. The DMA half and complete interrupts compute the next
 * half buffer, so pitch glides and volume fades are smooth to the single period.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Buzzer {
public:
    /** One note. hz 0 is a rest. Pitch glides from the last note over glideMs (cubic ease-out). Volume rises over
     *  attackMs to peak, falls to `hold` (share of peak, 0-255) by the start of the release, then to 0 over releaseMs. */
    struct Note {
        uint16_t hz;
        uint16_t ms;
        uint16_t glideMs;
        uint16_t attackMs;
        uint16_t releaseMs;
        uint8_t  peak;
        uint8_t  hold;
    };

    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);

    /** Starts a score (stops the one playing). The notes must stay in memory until it ends. */
    static void play(const Note *notes, uint8_t count);
    static void tone(uint16_t hz, uint16_t ms);
    static void stop();
    static bool playing();
    static void volume(uint8_t v);       /* 0-255, 0 = silent */
    static bool jingle(uint8_t n);       /* 1..count; false = no such jingle */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
