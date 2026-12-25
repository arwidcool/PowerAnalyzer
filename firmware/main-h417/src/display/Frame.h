#pragma once
// Frame - band drawing and the frame pacing, one frame per panel refresh. PORTABLE (board and PC).
//
// No frame buffer. A screen is a scene: a function that draws the whole screen into a Gfx. Frame sends a frame as
// bands of panel rows through two small buffers: it draws band n+1 (the scene, clipped to the band) while the DMA
// sends band n, so drawing and the bus overlap. Only the changed rectangles of the scene are sent (dirty()).
// Bands go out in the panel's own scan order (scan = true: MADCTL without row/column exchange, rows top to bottom), each
// behind the row the panel is reading and ahead of its next pass: no tearing. scan = false: the logical rows, as F23.
// One frame per TE edge; with no TE (count stays 0) one frame per CFG_LCD_TE_FALLBACK_US.
// Never waits: task() draws a band when a buffer is free, starts the DMA when the bus is free, and returns.

#include <stdint.h>

#include "Gfx.h"

namespace Frame {

struct Rect {
    int16_t x, y, w, h;   // logical screen pixels
};

typedef void (*Scene)(Gfx &g, const void *ctx);

struct Stats {
    uint32_t frames;      // frames sent
    uint32_t lastUs;      // the last frame: TE start to its last byte on the bus
    uint32_t worstUs;     // the longest frame since clearStats()
    uint32_t drawUs;      // the last frame: time spent drawing bands
    uint32_t drawWorstUs; // the longest drawing time since clearStats()
    uint32_t over;        // frames longer than CFG_LCD_FRAME_BUDGET_US
    uint32_t skipped;     // animation: TE edges with no new frame (the frame before was still going)
    uint32_t bands;       // bands sent
    uint32_t torn;        // rectangles the panel's scan overtook
    uint32_t teOdd;       // TE edges that did not fit the refresh time
    uint32_t scanUs;      // the panel's refresh time, 0 = not measured yet
};

// buf: bufPx pixels, 4-byte aligned, split into two band buffers. w x h: the logical screen. rotation 0..3 as
// Ili9488::Config. us: a microsecond clock.
void begin(uint16_t *buf, uint32_t bufPx, uint16_t w, uint16_t h, uint8_t rotation, bool scan, uint32_t (*us)());

void show(Scene s, const void *ctx);   // a new scene: the whole screen goes out at the next frame
void dirty(const Rect &r);             // part of the current scene changed
void dirtyAll();
void animate(bool on);                 // the whole screen every frame (the scene moves by itself)
bool busy();                           // a frame is being drawn: the scene and its data must not change
bool sending();                        // a frame is on its way: the band memory and the bus are in use
bool pending();                        // something waits for the next frame
bool next();                           // once per panel refresh, the last frame drawn: change the scene now
void task();

uint32_t     frameUs();                // start time of the frame being drawn (for animated scenes)
const Stats &stats();
void         clearStats();

// Screenshot, logical row-major RGB565 little-endian (Shot.h): rows y0 .. y0 + rows - 1 of the scene, drawn into the
// band memory. Only when !sending(); the next frame overwrites it. Returns the bytes; rows is set.
uint16_t       shotRows();
const uint8_t *shot(uint16_t y0, uint16_t &rows, uint32_t &bytes);

}  // namespace Frame
