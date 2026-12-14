#pragma once
// Ili9488 - the ILI9488 command layer (F23/F24): reset, init, window, brightness. PORTABLE (board and PC).
//
// Never waits. begin() starts the reset + init script; task(now_ms) runs it: one command and its parameters
// per bus-idle moment, timed gaps checked against now_ms. ready() is true when no script runs and the bus is
// idle; then window() opens CASET/PASET/RAMWR and the caller streams pixels with LcdBus::data().
// Interface: 8080 8-bit, COLMOD 0x55 (RGB565, 2 bytes per pixel, high byte first), ILI9488 datasheet V001 4.7.3.1.
// Addresses (window(), width(), height()): with Config::scan the panel's own columns and rows (320 x 480), else the
// rotated screen.

#include <stdint.h>

namespace Ili9488 {

struct Config {
    uint16_t w, h;            // panel native size: 320, 480
    uint8_t  rotation;        // 0..3, MADCTL table in Ili9488.cpp; 1 = landscape 480 x 320
    uint8_t  scan;            // 1 = MADCTL without rotation bits: the caller writes in panel order (display/Frame)
    uint8_t  bgr;             // MADCTL D3
    uint8_t  invert;          // 1 = INVON
    uint8_t  frmctr1, rtna;   // B1h parameters
    uint16_t reset_low_ms, reset_wait_ms, slpout_wait_ms;
};

enum class State : uint8_t { Off, Init, Ready, Busy };

void     begin(const Config &c, uint32_t now_ms);   // LcdBus::begin() first. Restarts from reset
void     task(uint32_t now_ms);
bool     ready();                                    // initialised, no script, bus idle
State    state();
const char *stateName();
uint16_t width();                                    // window() address range: columns
uint16_t height();                                   // rows
uint8_t  rotationMadctl(uint8_t rotation);           // MY MX MV of a rotation (no BGR)
bool     scripting();                                // a command script (window, brightness) is still going out
uint8_t  madctl();                                   // the MADCTL byte sent

bool window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);  // inclusive; false = not ready
bool brightness(uint8_t pct);                        // 51h WRDISBV + 53h BCTRL (drives CABC_PWM only)

}  // namespace Ili9488
