// Unit tests for Ili9488Model and png_write: own command-stream vectors.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../Ili9488Model.h"
#include "../png_write.h"

static int g_fail = 0, g_n = 0;
#define CHECK(c, ...)                                   \
  do {                                                  \
    g_n++;                                              \
    if (!(c)) { g_fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
  } while (0)

static void cmd(Ili9488Model &m, uint8_t c) { m.command(c); }
static void dat(Ili9488Model &m, std::initializer_list<uint8_t> b) {
  std::vector<uint8_t> v(b);
  m.data(v.data(), v.size());
}
static void win(Ili9488Model &m, int x0, int x1, int y0, int y1) {
  cmd(m, 0x2A); dat(m, {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1});
  cmd(m, 0x2B); dat(m, {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1});
}
static void on(Ili9488Model &m, uint8_t colmod, uint8_t madctl) {
  cmd(m, 0x01);
  cmd(m, 0x11);
  cmd(m, 0x3A); dat(m, {colmod});
  cmd(m, 0x36); dat(m, {madctl});
  cmd(m, 0x29);
}
// physical pixel RGB888 from the glass image
static void px(const Ili9488Model &m, int c, int r, uint8_t o[3]) {
  std::vector<uint8_t> img;
  m.render_physical(img);
  memcpy(o, &img[((size_t)r * Ili9488Model::kW + c) * 3], 3);
}
static bool is(const Ili9488Model &m, int c, int r, int R, int G, int B) {
  uint8_t o[3];
  px(m, c, r, o);
  return o[0] == R && o[1] == G && o[2] == B;
}

static void t_colmod66() {
  Ili9488Model m;
  on(m, 0x66, 0);
  win(m, 0, 319, 0, 479);
  cmd(m, 0x2C);
  dat(m, {0xFC, 0x00, 0x00});        // red
  dat(m, {0x00, 0xFC, 0x00});        // green
  dat(m, {0x00, 0x00, 0xFC});        // blue
  dat(m, {0x84, 0x40, 0x04});        // 0x84>>2=33, 0x40>>2=16, 1  (low 2 bits ignored: 0x07 -> 1)
  dat(m, {0x87, 0x43, 0x07});        // same 6-bit values: low 2 bits ignored
  CHECK(is(m, 0, 0, 255, 0, 0), "66 red");
  CHECK(is(m, 1, 0, 0, 255, 0), "66 green");
  CHECK(is(m, 2, 0, 0, 0, 255), "66 blue");
  uint8_t e33 = Ili9488Model::expand6(33), e16 = Ili9488Model::expand6(16), e1 = Ili9488Model::expand6(1);
  CHECK(is(m, 3, 0, e33, e16, e1), "66 mid value");
  CHECK(is(m, 4, 0, e33, e16, e1), "66 low bits ignored");
}
static void t_colmod55() {
  Ili9488Model m;
  on(m, 0x55, 0);
  win(m, 0, 319, 0, 479);
  cmd(m, 0x2C);
  dat(m, {0xF8, 0x00});  // red
  dat(m, {0x07, 0xE0});  // green
  dat(m, {0x00, 0x1F});  // blue
  dat(m, {0xFF, 0xFF});  // white
  dat(m, {0x80, 0x10});  // r5=16 g6=0 b5=16
  CHECK(is(m, 0, 0, 255, 0, 0), "55 red");
  CHECK(is(m, 1, 0, 0, 255, 0), "55 green");
  CHECK(is(m, 2, 0, 0, 0, 255), "55 blue");
  CHECK(is(m, 3, 0, 255, 255, 255), "55 white");
  uint8_t r = Ili9488Model::expand6((16 << 1) | (16 >> 4));
  CHECK(is(m, 4, 0, r, 0, r), "55 mid (%d)", r);
  // odd byte split across data() calls
  cmd(m, 0x2C);
  uint8_t a = 0xF8; m.data(&a, 1);
  uint8_t b = 0x00; m.data(&b, 1);
  CHECK(is(m, 0, 0, 255, 0, 0), "55 split bytes");
}
static void t_madctl() {
  // Logical corners (0,0) and (w-1,0) written as a red pixel; expected GRAM col,row by table.
  struct E { uint8_t mad; int c0, r0, c1, r1; } T[] = {
      {0x00, 0, 0, 319, 0},     {0x20, 0, 0, 0, 479},
      {0x40, 319, 0, 0, 0},     {0x60, 319, 0, 319, 479},
      {0x80, 0, 479, 319, 479}, {0xA0, 0, 479, 0, 0},
      {0xC0, 319, 479, 0, 479}, {0xE0, 319, 479, 319, 0},
  };
  for (const E &e : T) {
    for (int corner = 0; corner < 2; corner++) {
      Ili9488Model m;
      on(m, 0x66, e.mad);
      int w = (e.mad & 0x20) ? 480 : 320;
      int x = corner ? w - 1 : 0;
      win(m, x, x, 0, 0);
      cmd(m, 0x2C);
      dat(m, {0xFC, 0, 0});
      int ec = corner ? e.c1 : e.c0, er = corner ? e.r1 : e.r0;
      CHECK(is(m, ec, er, 255, 0, 0), "MADCTL 0x%02X corner %d expected (%d,%d)", e.mad, corner, ec, er);
      // exactly one lit pixel
      std::vector<uint8_t> img;
      m.render_physical(img);
      int lit = 0;
      for (size_t i = 0; i < img.size(); i += 3) lit += img[i] != 0;
      CHECK(lit == 1, "MADCTL 0x%02X lit=%d", e.mad, lit);
      // logical render puts it back at (x,0)
      std::vector<uint8_t> lg; int lw, lh;
      m.render_logical(lg, lw, lh);
      CHECK(lw == w && lh == ((e.mad & 0x20) ? 320 : 480), "logical dims");
      CHECK(lg[((size_t)0 * lw + x) * 3] == 255, "logical round trip 0x%02X", e.mad);
    }
  }
  // BGR: red bytes land as blue
  Ili9488Model m;
  on(m, 0x66, 0x08);
  win(m, 0, 0, 0, 0);
  cmd(m, 0x2C);
  dat(m, {0xFC, 0, 0});
  CHECK(is(m, 0, 0, 0, 0, 255), "BGR bit on RGB glass swaps");
  Ili9488Model g;
  g.set_glass_bgr(true);
  on(g, 0x66, 0x08);
  win(g, 0, 0, 0, 0);
  cmd(g, 0x2C);
  dat(g, {0xFC, 0, 0});
  CHECK(is(g, 0, 0, 255, 0, 0), "BGR bit on BGR glass is right");
}
static void t_window() {
  Ili9488Model m;
  on(m, 0x66, 0);
  win(m, 2, 4, 10, 11);
  cmd(m, 0x2C);
  for (int i = 0; i < 7; i++) dat(m, {(uint8_t)(4 * (i + 1) * 8), 0, 0});  // R = 32,64,..,224 (6-bit 8..56)
  // pixel order: (2,10)(3,10)(4,10)(2,11)(3,11)(4,11) then wrap to (2,10)
  uint8_t o[3];
  px(m, 2, 10, o); CHECK(o[0] == Ili9488Model::expand6((4 * 7 * 8) >> 2), "wrap overwrote (2,10): %d", o[0]);
  px(m, 3, 10, o); CHECK(o[0] == Ili9488Model::expand6((4 * 2 * 8) >> 2), "(3,10)");
  px(m, 4, 11, o); CHECK(o[0] == Ili9488Model::expand6((4 * 6 * 8) >> 2), "(4,11)");
  px(m, 5, 10, o); CHECK(o[0] == 0, "outside window untouched (5,10)");
  px(m, 2, 12, o); CHECK(o[0] == 0, "outside window untouched (2,12)");
  CHECK(m.pixels_written() == 7, "count %u", m.pixels_written());
  // single-row window wraps onto itself
  win(m, 100, 101, 50, 50);
  cmd(m, 0x2C);
  dat(m, {0xFC, 0, 0}); dat(m, {0, 0xFC, 0}); dat(m, {0, 0, 0xFC});
  CHECK(is(m, 100, 50, 0, 0, 255), "single row wrap");
  CHECK(is(m, 101, 50, 0, 255, 0), "single row 2nd");
}
static void t_ramwrc() {
  Ili9488Model m;
  on(m, 0x66, 0);
  win(m, 0, 3, 0, 0);
  cmd(m, 0x2C);
  dat(m, {0xFC, 0, 0}); dat(m, {0xFC, 0, 0});
  cmd(m, 0x3C);  // continue at pixel 2
  dat(m, {0, 0xFC, 0}); dat(m, {0, 0, 0xFC});
  CHECK(is(m, 0, 0, 255, 0, 0) && is(m, 1, 0, 255, 0, 0), "first two");
  CHECK(is(m, 2, 0, 0, 255, 0), "RAMWRC px2");
  CHECK(is(m, 3, 0, 0, 0, 255), "RAMWRC px3");
  cmd(m, 0x2C);  // RAMWR restarts at window origin
  dat(m, {0xFC, 0xFC, 0xFC});
  CHECK(is(m, 0, 0, 255, 255, 255), "RAMWR restart");
  // RAMWRC after a window change continues from the old pointer position (pixel 1)
  cmd(m, 0x3C);
  dat(m, {0, 0, 0}); 
  CHECK(is(m, 1, 0, 0, 0, 0), "RAMWRC continues at 1");
}
static void t_swreset() {
  Ili9488Model m;
  on(m, 0x55, 0xE8);
  win(m, 5, 9, 6, 8);
  cmd(m, 0x21);
  CHECK(m.display_on() && !m.sleeping() && m.inverted() && m.madctl() == 0xE8, "pre state");
  cmd(m, 0x01);
  CHECK(!m.display_on() && m.sleeping() && !m.inverted(), "flags cleared");
  CHECK(m.madctl() == 0 && m.colmod() == 0x66, "madctl/colmod reset");
  CHECK(m.sc() == 0 && m.ec() == 319 && m.sp() == 0 && m.ep() == 479, "window reset");
  // a write in progress ends
  cmd(m, 0x2C); cmd(m, 0x01);
  cmd(m, 0x11); cmd(m, 0x29);
  uint8_t d = 0xFC; m.data(&d, 1);  // parameter bytes of SWRESET: not pixel data
  CHECK(m.pixels_written() == 0, "no pixels after reset");
  // sleep/display off blank the glass
  win(m, 0, 0, 0, 0); cmd(m, 0x2C); dat(m, {0xFC, 0xFC, 0xFC});
  CHECK(is(m, 0, 0, 255, 255, 255), "on");
  cmd(m, 0x28); CHECK(is(m, 0, 0, 0, 0, 0), "display off blank");
  cmd(m, 0x29); cmd(m, 0x10); CHECK(is(m, 0, 0, 0, 0, 0), "sleep blank");
  cmd(m, 0x11); cmd(m, 0x21); CHECK(is(m, 0, 0, 0, 0, 0), "invert white->black");
  CHECK(is(m, 1, 1, 255, 255, 255), "invert black->white");
  cmd(m, 0x20); CHECK(is(m, 0, 0, 255, 255, 255), "invert off");
  // hardware reset
  m.hw_reset();
  CHECK(m.sleeping() && !m.display_on(), "hw reset");
}
static void t_unmodeled() {
  Ili9488Model m;
  on(m, 0x66, 0);
  uint32_t u = m.unmodeled_count();
  cmd(m, 0xE0); dat(m, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19});  // gamma
  cmd(m, 0xC0); dat(m, {0x17, 0x15});
  cmd(m, 0xB1); dat(m, {0xA0});
  CHECK(m.unmodeled_count() == u + 3, "unmodeled counted");
  win(m, 0, 0, 0, 0);
  cmd(m, 0x2C); dat(m, {0xFC, 0, 0});
  CHECK(is(m, 0, 0, 255, 0, 0), "still works");
  CHECK(m.warn_count() == 0, "no warnings");
  win(m, 10, 5, 0, 0);  // SC>EC refused
  CHECK(m.warn_count() == 1 && m.sc() == 0, "bad CASET refused");
}
static void t_png() {
  const int w = 7, h = 5;
  uint8_t img[w * h * 3];
  for (int i = 0; i < w * h * 3; i++) img[i] = (uint8_t)(i * 37 + 11);
  CHECK(png_write_rgb("D:/BetterSPICE-temp/agents/lcd-pc/t_small.png", w, h, img), "png write");
  // multi-block: > 65535 raw bytes
  static uint8_t big[320 * 480 * 3];
  for (size_t i = 0; i < sizeof big; i++) big[i] = (uint8_t)((i / 3) % 320 + (i % 3) * 50 + (i / 960));
  CHECK(png_write_rgb("D:/BetterSPICE-temp/agents/lcd-pc/t_big.png", 320, 480, big), "png big write");
  CHECK(png_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u, "crc32 check value");
  CHECK(png_adler32((const uint8_t *)"Wikipedia", 9) == 0x11E60398u, "adler32 check value");
}

int main() {
  t_colmod66(); t_colmod55(); t_madctl(); t_window(); t_ramwrc(); t_swreset(); t_unmodeled(); t_png();
  printf("%d checks, %d wrong\n", g_n, g_fail);
  printf(g_fail ? "TESTS BAD\n" : "TESTS PASS\n");
  return g_fail != 0;
}
