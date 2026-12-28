/*
 * board/Pins.h - every V203 pin a module does not own yet, at its safe level (FIRMWARE-LIST item 2).
 *
 * PWR_HOLD: low after a power-on, pin or unknown reset (cold start is OFF). After a watchdog or software reset it
 * gets back the level saved in BKP DATAR1, as the first thing begin() does: the 1 uF on the switch gate bridges
 * only about 100 ms (POWER-KEY-LED-CONTROLLER-SPEC.md). TX_TO_BOARD stays low until the H417's HELLO.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Pins {
public:
    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);

    /** Every table pin to its safe level, PWR_HOLD included. The safe state (Ladder::safeState). */
    static void safeAll();

    /** The boot walk is over: verify() now expects the timer and UART pins at their peripherals. */
    static void handOver();

    /** PWR_HOLD and its copy in BKP DATAR1 (kept over a watchdog or software reset). */
    static void setPowerHold(bool on);
    static bool powerHold();

    /** Backlight % in the same register: a restart with the power on keeps the screen lit (loader and Backlight::begin). */
    static void    saveLight(uint8_t percent);
    static uint8_t light();

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
