/*
 * board/UsbPd.h - test stage S15 / F18: USB-C PD sink on the on-chip USBPD controller (RM ch. 24).
 *
 * Owner 2026-12-26 ("Yes, 20 V too"): a fixed 21 V PDO with 3 A or more, else a PPS APDO that covers 21 V at 3 A (repeated every
 * CFG_PD_PPS_REFRESH_MS), else a fixed 20 V PDO with 3 A or more. Anything else is refused: the sink answers with a vSafe5V
 * request and Capability Mismatch, never another voltage.
 *
 * Three parts: PdPolicy (what to say and when) and PdSoftRx (receiver for HCLK over 120 MHz) have no registers and are tested
 * on the PC; UsbPd.cpp is the chip. No waits anywhere. Why and where the rules come from: notes/usb-pd-2026-12-26/RESEARCH.md.
 *
 * sourceGate() is the one check SourceEnable makes before EN_COS: on the 24 V input PD does not matter; on USB-C
 * alone the output needs contractOk(). task() turns the output off if the contract goes while it is on.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

class UsbPd {
public:
    static void begin();
    static void task();

    static bool        contractOk();   /* 21 or 20 V at 3 A in place */
    static bool        contract(uint16_t &mv, uint16_t &ma);   /* agreed: 5 V when refused, 0 without a plug. Returns contractOk() */
    static bool        regaining();    /* restarted on USB power: the contract is not back yet */
    static const char *sourceGate();   /* nullptr = the output may run, else why not */

    static bool        lendDma(uint8_t ch, bool on);   /* DMA2 ch4 or ch8 to the logic port and back. false: not now */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
