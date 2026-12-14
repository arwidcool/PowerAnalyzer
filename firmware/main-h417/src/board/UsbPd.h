/*
 * board/UsbPd.h - test stage S15 / F18: USB-C PD sink on the on-chip USBPD controller (RM ch. 24).
 *
 * Owner lock 2026-11-14: the one contract is 21 V 3 A. A fixed 21 V PDO with 3 A or more is requested first, else a
 * PPS APDO that covers 21 V at 3 A (request 21.00 V 3 A, repeated every CFG_PD_PPS_REFRESH_MS). Anything else is
 * refused: the sink answers with a vSafe5V request and Capability Mismatch, never another voltage.
 *
 * CC attach on the USBPD comparators (1 ms poll in task()), CC_SEL to the live line, BMC receive by DMA into DTCM.
 * The interrupt answers GoodCRC (TIM6 one-shot for the inter-frame gap) and queues the message; task() runs the
 * policy: Source_Capabilities, Request, Accept, PS_RDY, Wait, Reject, Soft_Reset, Hard Reset, Get_Sink_Cap.
 * No waits anywhere.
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

    static bool        contractOk();   /* 21 V 3 A contract in place */
    static const char *sourceGate();   /* nullptr = the output may run, else why not */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
