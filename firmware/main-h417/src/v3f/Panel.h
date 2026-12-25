/*
 * v3f/Panel.h - the display, run by the V3F core (owner 2026-12-14): band drawing (no frame buffer), panel, the front panel screens.
 *
 * Boot: pinsBeforeWake() (FSMC bus, TE line, buffer enable: shared registers), then start() after the wake starts the
 * panel reset and init script. Until the fonts are in (v3f/SdFonts) the panel shows the ground colour; with no
 * fonts it shows one solid fault colour, no text (no font is in flash).
 * task() each loop pass: panel script, flush, requests from V5F (console 'lcd', 'shot'), the key events, and the live
 * screens (display/PanelScreen) from V5F's snapshot (seqlock, include/shared_ui.hpp), redrawn only where they changed.
 * The portable driver is src/display (Ili9488, Gfx, Home, TestScreens); the bus is v3f/LcdBus_h417.
 */
#pragma once

#include <stdint.h>

namespace Panel {

void pinsBeforeWake();
void start(bool intro);   // intro: play CFG_INTRO_CLIP once before the home screen, unless switched off in Setup
void task();
bool fileWaiting();   // a panel file request waits for a web card operation: SdIo starts no new one

}  // namespace Panel
