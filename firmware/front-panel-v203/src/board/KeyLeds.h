/*
 * board/KeyLeds.h - the 24 key LEDs and the POWER LED, all SK6812MINI-EA (FIRMWARE-LIST items 6 and 9).
 *
 * TIM1 sends a frame between key scans (Matrix owns TIM1): CH1 PWM on PA8 for the key chain, CH3N on PB15 for the
 * POWER LED, one DMA compare value per bit (ch2, ch6). The key-scan interrupt asks frameDue() after every scan; a
 * frame goes out when something changed, and every CFG_LED_ANIM_MS while a LED blinks or pulses. The CPU only
 * encodes colours into compare values; the waveform is the timer's.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class KeyLeds {
public:
    enum Mode : uint8_t { Off = 0, Steady, Blink1, Blink4, Pulse, SlowPulse };   /* SlowPulse: POWER LED in standby */
    static constexpr uint8_t kCount = 24u;
    static constexpr uint8_t kPower = 0xFFu;   /* index of the POWER LED in set() */

    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);

    /** One LED (0-23, or kPower). Colour 0xRRGGBB. */
    static void set(uint8_t index, uint32_t rgb, Mode mode);
    static void setAll(uint32_t rgb, Mode mode);
    /** 0-255, before the current cap. */
    static void brightness(uint8_t level);
    /** Built-in theme by number (link v2 THEME, ids in main-h417/PANEL-H417-BRIEF.md). false = no such theme. */
    static bool theme(uint8_t id);
    /** Own theme: effect 0-7, colours 0xRRGGBB, period 200-60000 ms. false = out of range, nothing changed. */
    static bool custom(uint8_t fx, uint32_t a, uint32_t b, uint16_t periodMs);
    /** The clock changed (Clock::task): new bit times, and a frame. The key scan takes its step time with that frame. */
    static void retune();
    /** Dark: no key LED lights (standby). The POWER LED stays as set. */
    static void dark(bool on);

    /** Key-scan interrupt: true with the buffers when a frame should go out now. */
    static bool frameDue(uint32_t ms, const uint8_t *&keys, uint16_t &nKeys, const uint8_t *&pwr, uint16_t &nPwr);

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
