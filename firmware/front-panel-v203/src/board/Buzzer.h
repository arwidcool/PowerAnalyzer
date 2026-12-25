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
     *  attackMs to peak, falls to `hold` (share of peak, 0-255) by the start of the release, then to 0 over releaseMs.
     *  The fields after `hold` are optional (0 = off), research/D-buzzer-sound.md:
     *  fromHz      glide start after a rest (a scoop from silence)
     *  vibCents    vibrato depth, +- cents; vibRateX10 its rate in 0.1 Hz; vibDelayMs before it fades in
     *  chordMs     chord cycling: the note, then +semi1, then +semi2 semitones, chordMs each (fuses to a chord)
     *  width0/1    pulse width, 255 = 50 % (full, hollow) .. 32 = 6 % (thin, nasal), swept across the note.
     *              Narrower is also quieter: the drive's level is its duty. 0 = 255. */
    struct Note {
        uint16_t hz;
        uint16_t ms;
        uint16_t glideMs;
        uint16_t attackMs;
        uint16_t releaseMs;
        uint8_t  peak;
        uint8_t  hold;
        uint16_t fromHz = 0u;
        uint8_t  vibCents = 0u;
        uint8_t  vibRateX10 = 0u;
        uint16_t vibDelayMs = 0u;
        uint8_t  chordMs = 0u;
        uint8_t  semi1 = 0u;
        uint8_t  semi2 = 0u;
        uint8_t  width0 = 0u;
        uint8_t  width1 = 0u;
    };

    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);

    /** Starts a score (stops the one playing). The notes must stay in memory until it ends. play, tone and stop may be
     *  called from anywhere: the buzzer's own interrupt carries them out at once. */
    static void play(const Note *notes, uint8_t count);
    static void tone(uint16_t hz, uint16_t ms);
    static void stop();
    static bool playing();
    static void retune();                /* the clock changed (Clock::task) */
    static void volume(uint8_t v);       /* 0-255, 0 = silent */
    static bool jingle(uint8_t n);       /* 1..count; false = no such jingle */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
