/*
 * board/Protect.h - F21 short guard and the supply-drop fault.
 *
 * Fold (F21): a short folds the current to ~67 mA whatever the limit (S9.1). Every IN2 reading (OutCurrent, the
 * existing measurement path) is checked while K1 is closed and the LDO is on: over the applied ISET limit by
 * CFG_ILIM_TRIP_MARGIN_MA for CFG_ILIM_TRIP_MS. Trip order: K1 open, EN_COS low, VSET 0, fault ILIM_TRIP.
 * Every reading goes in as it lands.
 *
 * Power limit (F22): the LDO's mean power over CFG_LDO_P_MAX_MW lowers the current limit to what it takes, and gives the
 * set limit back by itself. No fault, the output stays on. Near 0 V out the hardware foldback is lower than this.
 *
 * Supply drop: with the buck on, a fault when PSU_VMON (TPC51701 IN4) is under CFG_SUPPLY_LOW_MV (hysteresis),
 * PSU_OK stays low, or PG_LMR falls after it was high. The hardware has already dropped the buck and LDO.
 * Firmware order: K1 open, EN_COS low, VSET 0, EN_LMR low, then fault SUPPLY_DROP with the input mV.
 * The pump is left to the hardware ('pump 0' under load is the hazard S7.10 guards). Never waits.
 */
#pragma once

#include <stdint.h>

#include "system/Console.h"

class Protect {
public:
    static void task();
    static void foldSample(uint32_t nowUs, uint32_t ua);   /* from OutCurrent, task context */
    static bool foldArmed();                               /* wants fast current reads */
    static void fold(bool on);                             /* the short guard on or off, as the console's 'fold' */
    static bool foldOn();
    static bool powerMw(uint32_t mw);                      /* LDO power limit; false = out of range */
    static uint32_t powerMw();
    static bool powerLimited();                            /* F22 holds the current under the set limit */
    /* Over-current trip: over ma for delayUs without a break, the same trip as the short guard. An extra guard under the
     * current limit, off while ma is CFG_ISET_MAX_MA. It takes nothing away from the others. */
    static void overCurrent(uint32_t ma, uint32_t delayUs);
    static uint32_t overMa();
    static uint32_t overDelayUs();
    static bool vinMv(uint32_t &mv, uint32_t maxAgeMs);

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
