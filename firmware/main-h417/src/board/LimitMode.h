/*
 * board/LimitMode.h - the setting "At the limit": Hold current (default), Fold back, Turn off (board/LimitLogic.h).
 * Protect::foldSample calls sample() with every current reading and gives cap() to Setpoints::isetCap beside F22's.
 * Saved by v5f/PanelUi in its limits record. Never waits.
 */
#pragma once

#include <stdint.h>

#include "board/LimitLogic.h"

namespace LimitMode {

void            sample(uint32_t dtUs, uint32_t ma);   /* may turn the output off: fault LIMIT_OFF */
uint32_t        cap(uint32_t ma);                     /* the lower of ma and the folded current */
bool            watches();                            /* Fold or Trip is set: wants fast current reads */
bool            folded();
LimitLogic::Set get();
void            set(LimitLogic::Set s);
enum class State : uint8_t { None, AtLimit, Folded, Tripped };
State           state();

void cmd(uint8_t argc, char **argv);   /* 'atlimit', registered in Protect::cmds */

}  // namespace LimitMode
