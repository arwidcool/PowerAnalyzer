#pragma once
/*
 * v3f/Play.h - images and clips from the SD card to the panel, full screen, up to 30 frames a second. V3F only.
 *
 * File: <NAME>.PAV in the card root, made by tools/lcd_clip.py. Block 0 is the header, then the frames: 320 x 480
 * RGB565, high byte first, in the panel's own row order. The bytes go card -> RAM -> panel by the two DMAs and are
 * never touched by the CPU. One frame = a picture: it stays on the screen. A clip played once ends in Done, and
 * Panel shows the home screen at once.
 * A frame starts on a TE edge with enough of it in RAM to stay ahead of the panel's row scan: nothing tears.
 * PORTABLE: uses v3f/SdCard.h, v3f/Fat32.h, display/Ili9488.h and LcdBus.h only (test/play_test.cpp).
 * Never waits: task() each loop pass, after SdCard::task(), only while the screen is not being drawn by Frame.
 */
#include <stdint.h>

namespace Play {

enum class State : uint8_t { Off, Opening, Playing, Held, NoCard, NoFile, BadFile, Fragmented, ReadError, Broken, Done };

struct Stats {
    uint32_t frames;   // shown since start()
    uint32_t late;     // frames that came more than one frame time late
    uint32_t torn;     // frames the panel's row scan caught up with: the card was too slow
    uint16_t fps100;   // measured over the last second, x 100
};

void         start(const char *name83, bool loop, uint32_t (*us)());   // "DEMO    PAV"
void         stop();       // at once; the bus is free when Ili9488::ready()
void         task();
State        state();
bool         active();     // Opening, Playing or Held: the screen is the player's
bool         busy();       // a frame is going out
const Stats &stats();
uint8_t     *ring();       // 240 KB, free while not active(): the SD test's buffer, the web upload's pages
void         hold(bool on);  // a clip asked for does not start yet: a part of the ring is lent (main.cpp)
bool         waits();      // ... and one was asked for: the card is free until then
bool         ringFree();   // not active(), and the last piece of a stopped clip has left for the panel

}  // namespace Play
