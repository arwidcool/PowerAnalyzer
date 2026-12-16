/*
 * board/ScpiBoard.h - the instrument behind net/Scpi: ScpiDev (declared in net/Scpi.h) on the board's modules.
 * MEAS averages the acquisition's own samples over the aperture; it starts the acquisition when it is off and stops
 * it again CFG_MEAS_KEEP_MS after the last one.
 */
#pragma once

namespace ScpiBoard {
void task();
}
