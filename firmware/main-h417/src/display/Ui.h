#pragma once
// Ui - the colours and drawing helpers every screen shares (DISPLAY-UI-SPEC section 1, the BetterSPICE tokens).
// PORTABLE (board and PC).

#include <stdint.h>

#include "Gfx.h"

namespace Ui {

constexpr uint16_t kGround  = Gfx::rgb(0x0D, 0x0D, 0x0D);
constexpr uint16_t kSurface = Gfx::rgb(0x1A, 0x1A, 0x1A);
constexpr uint16_t kRaised  = Gfx::rgb(0x22, 0x22, 0x22);
constexpr uint16_t kRule    = Gfx::rgb(0x2A, 0x2A, 0x2A);
constexpr uint16_t kText    = Gfx::rgb(0xFF, 0xFF, 0xFF);
constexpr uint16_t kMuted   = Gfx::rgb(0x88, 0x88, 0x88);
constexpr uint16_t kDim     = Gfx::rgb(0x6E, 0x6E, 0x6E);
constexpr uint16_t kAccent  = Gfx::rgb(0xFF, 0x6B, 0x00);
constexpr uint16_t kOk      = Gfx::rgb(0x22, 0xC5, 0x5E);
constexpr uint16_t kDanger  = Gfx::rgb(0xEF, 0x44, 0x44);

// Text placed by baseline: every font shares the baseline, so mixed sizes line up. put() returns the x after it.
int  put(Gfx &g, int x, int base, const char *s, const Fonts::Font &f, uint16_t c);
void putR(Gfx &g, int xr, int base, const char *s, const Fonts::Font &f, uint16_t c);
void putC(Gfx &g, int cx, int base, const char *s, const Fonts::Font &f, uint16_t c);
// Card: surface fill, 1 px border, 2 px radius.
void box(Gfx &g, int x, int y, int w, int h, uint16_t border, uint16_t fill = kSurface);
// Anti-aliased capsule ring (radius h / 2) and a 7 px dot.
void capsule(Gfx &g, int x, int y, int w, int h, uint16_t c);
void disc(Gfx &g, int x, int y, uint16_t c);

}  // namespace Ui
