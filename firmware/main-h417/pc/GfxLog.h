#pragma once
// PC build only: log of every text the UI draws (F25). The real src/display/Gfx.cpp runs unchanged;
// GfxLogged.cpp renames its text()/num() and GfxShim.cpp puts logging wrappers in front.
#include <cstdint>
#include <string>
#include <vector>

#include "../src/display/Gfx.h"

struct TextRun {
  std::string s;
  std::string font;       // Fonts::Font::name ("mono" with scale in 'scale', "xl", "value", ...)
  int scale;
  int x, y, w, h;         // cell box in frame pixels
  uint16_t fg, bg;        // RGB565; bg = what was behind the text (explicit bg, else the commonest pixel in the box)
  bool bg_explicit;
};

namespace GfxLog {
std::vector<TextRun> &runs();
void clear();
void enable(bool on);   // off while Frame draws bands: one log entry per text, from the whole-screen render
}

// Implemented in GfxLogged.cpp (the unchanged Gfx.cpp under renamed members).
int gfx_real_text(Gfx &g, int x, int y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale);
int gfx_real_num(Gfx &g, int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg);
