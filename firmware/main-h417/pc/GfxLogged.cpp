// The real src/display/Gfx.cpp, compiled with text() and num() renamed so GfxShim.cpp can log them.
// Nothing in src/display/ is edited.
#include <string.h>

#include "LcdBus.h"
#include "../src/display/Fonts.h"
#include "../src/display/Ili9488.h"

#define text gfx_real_text_m
#define num gfx_real_num_m
#include "../src/display/Gfx.cpp"

#include "GfxLog.h"
int gfx_real_text(Gfx &g, int x, int y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale) {
  return g.text(x, y, s, fg, bg, scale);
}
int gfx_real_num(Gfx &g, int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg) {
  return g.num(x, y, s, f, fg, bg);
}
#undef text
#undef num
