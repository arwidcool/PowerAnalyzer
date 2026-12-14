// rv32cycles bench (OPT-V3F): the real src/display code (Gfx, Frame, Home, TestScreens, FontPack) at -Os, run by
// tools/rv32cycles. LcdBus is a stub that is never busy, so the bench measures drawing only: the cycles between two
// LcdBus::data() calls are one band. Marks: id 1 = band (value = bytes), id 2 = frame end (value = scene),
// id 3 = band size of the runs that follow.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "LcdBus.h"
#include "display/FontPack.h"
#include "display/Frame.h"
#include "display/Home.h"
#include "display/Ili9488.h"
#include "display/TestScreens.h"

#include "board_config.h"

namespace {
inline void mark(uint32_t id, uint32_t v)
{
    register uint32_t a0 asm("a0") = id;
    register uint32_t a1 asm("a1") = v;
    register uint32_t a7 asm("a7") = 2;
    asm volatile("ecall" : : "r"(a0), "r"(a1), "r"(a7) : "memory");
}
uint32_t s_te;
uint32_t clockUs()
{
    uint32_t c;
    asm volatile("csrr %0, cycle" : "=r"(c));
    return c / 100u;   // conservative cycles at 100 MHz
}
}  // namespace

extern "C" {
void *memcpy(void *d, const void *s, size_t n) { uint8_t *o = (uint8_t *)d; const uint8_t *i = (const uint8_t *)s; while (n--) *o++ = *i++; return d; }
void *memset(void *d, int c, size_t n) { uint8_t *o = (uint8_t *)d; while (n--) *o++ = (uint8_t)c; return d; }
int memcmp(const void *a, const void *b, size_t n) { const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b; for (; n; n--, x++, y++) if (*x != *y) return *x - *y; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (uint8_t)*a - (uint8_t)*b; }
char *strcpy(char *d, const char *s) { char *o = d; while ((*o++ = *s++)) {} return d; }
int strncmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { if (*a != *b) return (uint8_t)*a - (uint8_t)*b; if (!*a) return 0; } return 0; }
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
}

namespace LcdBus {
void begin() {}
void reset(bool) {}
void cmd(uint8_t) {}
void data(const uint8_t *, uint32_t n) { if (n > 64u) mark(1, n); }
bool busy() { return false; }
uint32_t frames_te() { return ++s_te; }
}  // namespace LcdBus

namespace {
uint16_t s_band[2u * 76800u] __attribute__((aligned(4)));
Home::View s_view;
void sceneTest(Gfx &g, const void *s) { static_cast<const TestScreens::Screen *>(s)->draw(g); }
void sceneHome(Gfx &g, const void *v) { Home::draw(g, *static_cast<const Home::View *>(v)); }

void run()
{
    uint32_t n = 0;
    while (Frame::pending() || Frame::busy()) {
        Ili9488::task(n++);
        Frame::task();
    }
}
}  // namespace

int main(const uint8_t *fonts, uint32_t bytes)
{
    if (FontPack::load(fonts, bytes) != FontPack::Status::Ok) return 3;
    Ili9488::Config c = {};
    c.w = CFG_LCD_W; c.h = CFG_LCD_H; c.rotation = CFG_LCD_ROTATION; c.scan = 1; c.bgr = 1;
    c.frmctr1 = CFG_LCD_FRMCTR1; c.rtna = CFG_LCD_RTNA;
    Ili9488::begin(c, 0);
    for (uint32_t t = 0; !Ili9488::ready(); t++) Ili9488::task(t * 200u);
    static const uint32_t kBand[] = {2560u, 7680u, 15360u, 30720u, 76800u};   // 8, 24, 48, 96, 240 panel rows per buffer
    for (uint32_t bp : kBand) {
        mark(3, bp);
        Frame::begin(s_band, 2u * bp, 480, 320, CFG_LCD_ROTATION, true, clockUs);
        for (uint8_t i = 0; i < TestScreens::kCount; i++) {
            const TestScreens::Screen &s = TestScreens::kScreens[i];
            if (strcmp(s.name, "home") != 0 && !s.animated) continue;
            Frame::show(sceneTest, &s);
            Frame::animate(false);
            run();
            mark(2, i);
        }
        // live update: voltage and current digits change
        s_view = Home::kMockup;
        Frame::show(sceneHome, &s_view);
        run();
        Home::View v = s_view;
        strcpy(v.v, "3.2998");
        strcpy(v.i, "12.470");
        Frame::Rect r[Home::kParts];
        const uint8_t k = Home::changed(s_view, v, r);
        s_view = v;
        for (uint8_t j = 0; j < k; j++) Frame::dirty(r[j]);
        mark(4, 0);
        run();
        mark(2, 100);
    }
    return 0;
}

extern "C" __attribute__((section(".text.start"), naked)) void _start()
{
    asm volatile(
        "la t0, __bss_start\n la t1, __bss_end\n1: bgeu t0, t1, 2f\n sw zero, 0(t0)\n addi t0, t0, 4\n j 1b\n2:\n"
        "mv s0, a0\n mv s1, a1\n"
        "la s2, __init_start\n la s3, __init_end\n3: bgeu s2, s3, 4f\n lw t0, 0(s2)\n jalr t0\n addi s2, s2, 4\n j 3b\n4:\n"
        "mv a0, s0\n mv a1, s1\n call main\n li a7, 1\n ecall\n");
}
