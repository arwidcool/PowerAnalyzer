#pragma once
// Shot - the framebuffer to the PC (F24). PORTABLE: framing here, the link is a Transport.
//
// Frame on the wire, exactly:
//   SHOT <w> <h> <fmt> <nbytes> <crc32>\r\n     decimal w h nbytes, fmt RGB565 or RGB666, crc32 8 lowercase hex
//   <nbytes raw payload bytes>
//   \r\nSHOT END\r\n
// crc32 = zlib CRC-32 (poly 0xEDB88320 reflected, init and xorout 0xFFFFFFFF) of the payload.
// RGB565 payload: the framebuffer as it is in RAM, row-major from the top-left of the logical (rotated) screen,
// 2 bytes per pixel, little-endian: low byte first (G2..G0 B4..B0), then (R4..R0 G5..G3).
//
// Never waits: task() does one step per call. The CRC runs CFG_SHOT_CHUNK bytes per call before anything is
// sent (the header carries it). The payload goes out in pieces straight from the framebuffer (no copy), so the
// frame must not be drawn on until active() is false: the console refuses drawing while a shot runs.
// The same frame goes over USB later (S16) with a USB Transport; nothing here changes.

#include <stdint.h>

namespace Shot {

struct Transport {
    bool (*claim)();                                // take the link for one frame: false = not yet, asked again
    bool (*send)(const uint8_t *p, uint32_t n);     // start sending n bytes: false = link busy, asked again
    bool (*idle)();                                 // the last send has left
    void (*release)();                              // give the link back
};

enum class State : uint8_t { Idle, Crc, Claim, Header, Payload, Trailer, Drain };

// false if a shot is already running or the arguments are bad. fmt: "RGB565" or "RGB666".
bool start(const Transport &t, const uint8_t *payload, uint32_t n, uint16_t w, uint16_t h, const char *fmt,
           uint32_t chunk);
void     task();
void     cancel();                                  // stop now; the link is released if it was claimed
bool     active();
State    state();
const char *stateName();
uint32_t sent();                                    // payload bytes handed to the link
uint32_t crc();                                     // CRC of the current / last frame
uint32_t shots();                                   // frames completed

uint32_t crc32(uint32_t crc, const uint8_t *p, uint32_t n);   // zlib crc32(): start with crc = 0
uint8_t  header(char *out, uint16_t w, uint16_t h, const char *fmt, uint32_t n, uint32_t crc);  // returns length

}  // namespace Shot
