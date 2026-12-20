/*
 * Ladder.cpp - THE ORDER: the panel's boot rungs on one screen. Append only (a rung's number is its fault code).
 *
 * One rung per FIRMWARE-LIST item as it lands. P1 (panel alone on power): clock, safe pins. P2: keys, encoder.
 */
#include "system/Ladder.h"

#include "board_config.h"
#include "pa_cold.h"

#include "board/Buzzer.h"
#include "board/Clock.h"
#include "board/Encoder.h"
#include "board/Matrix.h"
#include "board/Pins.h"

/* Append only - see the note above. */
enum class Rung : uint8_t {
    Pins,    /* first: PWR_HOLD back to its saved level within the 100 ms the gate capacitor holds */
    Clock,
    Matrix,  /* item 7 */
    Encoder, /* item 8 */
    Buzzer,  /* item 10 */
    Count,
    None = Ladder::kNoRung
};

using L = Ladder;

static constexpr uint8_t r(Rung x) { return (uint8_t)x; }

/* clang-format off */
PA_COLD_DATA const L::Step L::kSteps[] = {
/*  rung                phase         name           crit         needs              budget ms           begin         verify         suspend  resume */
  { r(Rung::Pins),      Phase::Core,  "pins safe",   L::Critical, r(Rung::None),     10,                 Pins::begin,  Pins::verify,  nullptr, nullptr },
  { r(Rung::Clock),     Phase::Core,  "clock",       L::Critical, r(Rung::None),     CFG_CLOCK_BUDGET_MS, Clock::begin, Clock::verify, nullptr, nullptr },
  { r(Rung::Matrix),    Phase::App,   "keys",        L::Degraded, r(Rung::Clock),    10,                 Matrix::begin, Matrix::verify, nullptr, nullptr },
  { r(Rung::Encoder),   Phase::App,   "encoder",     L::Degraded, r(Rung::Clock),    10,                 Encoder::begin, Encoder::verify, nullptr, nullptr },
  { r(Rung::Buzzer),    Phase::App,   "buzzer",      L::Degraded, r(Rung::Clock),    10,                 Buzzer::begin, Buzzer::verify, nullptr, nullptr },
};
/* clang-format on */

const uint8_t L::kStepCount = sizeof(kSteps) / sizeof(kSteps[0]);

static_assert(sizeof(L::kSteps) / sizeof(L::kSteps[0]) == (size_t)Rung::Count, "ladder and Rung disagree");

/* A Critical rung is down: every pin to its safe level, PWR_HOLD low. */
void L::safeState()
{
    Pins::safeAll();
}
