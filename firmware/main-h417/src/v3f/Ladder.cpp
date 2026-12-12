/*
 * Ladder.cpp - THE ORDER, for the main board V3F core (CH32H417QEU6).
 *
 * The bring-up order, the dependencies, the budgets and the failure policy, on one screen. No logic here.
 * RUNGS THAT ARE NOT IMPLEMENTED ARE NOT LISTED.
 *
 * ADDING A RUNG: APPEND to the Rung enum, never insert or renumber (the fault code IS the rung number).
 */
#include "system/Ladder.h"

#include "board_config.h"

#include "board/Clock.h"
#include "board/Cores.h"
#include "board/DebugUart.h"
#include "board/Pins.h"
#include "board/Vio.h"

/* Append only - see the note above. */
enum class Rung : uint8_t {
    Clock,
    Vio,
    DebugUart,
    Pins,
    Cores,
    Count,
    None = Ladder::kNoRung
};

static constexpr uint8_t r(Rung x) { return static_cast<uint8_t>(x); }

using L = Ladder;

/* clang-format off */
constexpr L::Step L::kSteps[] = {
/*  rung                phase         name           crit         requires          ms   begin         verify             suspend             resume            */
/* --- core --------------------------------------------------------------------------------------------------------------------------------------------- */
  { r(Rung::Clock),     Phase::Core,  "clock",       L::Critical, r(Rung::None),    10, nullptr,      Clock::verify,     nullptr,            nullptr           },
/* VIO18 is set in main() before any pin: every signal pin's I/O level depends on it. */
  { r(Rung::Vio),       Phase::Core,  "vio18",       L::Critical, r(Rung::None),    10, nullptr,      Vio::verify,       nullptr,            nullptr           },
  { r(Rung::DebugUart), Phase::Core,  "debug uart",  L::Critical, r(Rung::Vio),     10, nullptr,      DebugUart::verify, DebugUart::suspend, DebugUart::resume },
/* Output controls with no pull resistor, held low before anything else runs. */
  { r(Rung::Pins),      Phase::Core,  "pins safe",   L::Critical, r(Rung::Vio),     10, Pins::begin,  Pins::verify,      nullptr,            nullptr           },
/* --- the second core: a missing V5F image is a fault, not a hang ------------------------------------------------------------------------------------- */
  { r(Rung::Cores),     Phase::Core,  "v5f",         L::Degraded, r(Rung::Clock),  250, Cores::begin, Cores::verify,     nullptr,            nullptr           },
};
/* clang-format on */

const uint8_t L::kStepCount = sizeof(kSteps) / sizeof(kSteps[0]);

static_assert(sizeof(L::kSteps) / sizeof(L::kSteps[0]) == (size_t)Rung::Count, "ladder and Rung disagree");

/* A Critical rung is down: every unpulled control to its safe level. */
void L::safeState()
{
    Pins::safeAll();
}
