/* leds_test.cpp - why can a run of key lights go dark while the rest stay lit (FP.54)?
 *
 * The real KeyLeds.cpp, Matrix.cpp, Link.cpp and Power.cpp on a model of TIM1, DMA1 and a chain of 24 SK6812:
 * link bytes in, light pulses out, colours held by each light. Interrupts have one level, as on the board. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "board/Backlight.h"
#include "board/Buzzer.h"
#include "board/Clock.h"
#include "board/Fan.h"
#include "board/KeyLeds.h"
#include "board/Link.h"
#include "board/Matrix.h"
#include "board/Pins.h"
#include "board/Power.h"
#include "board/Rtc.h"
#include "board/Sense.h"
#include "board_config.h"
#include "board_pins.h"
#include "system/Arduino_v203.h"
#include "system/Dma_v203.h"
#include "system/Fmt.h"
#include "system/Hal.h"

GPIO_TypeDef r_ga, r_gb; DMA_TypeDef r_dma; DMA_Channel_TypeDef r_ch[9]; TIM_TypeDef r_t1; USART_TypeDef r_u1;
AFIO_TypeDef r_af; EXTI_TypeDef r_ex;
extern "C" void DMA1_Channel2_IRQHandler(void);
extern "C" void DMA1_Channel5_IRQHandler(void);
extern "C" void USART1_IRQHandler(void);
extern "C" void EXTI15_10_IRQHandler(void);

/* ---- chain of 24 lights ---- */
constexpr uint32_t kCnt = 100u;                 /* timer counts a us */
struct Chain {
    uint32_t held[24] = {}, sh[24] = {};
    uint32_t nb = 0u, from = 0u;                /* bits since the last latch, first light that got them */
    uint64_t last = 0u;                         /* end of the last pulse */
    uint32_t resetUs = 80u;
    void latch()
    {
        if (nb == 0u) return;
        for (uint32_t i = from; i < 24u && (i - from + 1u) * 24u <= nb; i++) held[i] = sh[i];
        nb = 0u;
    }
    void bit(uint32_t at, uint64_t t, bool b)
    {
        if (nb != 0u && t > last && t - last > (uint64_t)resetUs * kCnt) latch();
        if (nb == 0u) from = at;
        const uint32_t i = at + nb / 24u;
        if (i < 24u) sh[i] = (sh[i] << 1 | (b ? 1u : 0u)) & 0xFFFFFFu;
        nb++;
        last = t;
    }
    void quiet(uint64_t t) { if (t > last && t - last > (uint64_t)resetUs * kCnt) latch(); }   /* never cuts a frame in two */
    uint32_t lit() const { uint32_t m = 0u; for (int i = 0; i < 24; i++) if (held[i]) m |= 1u << i; return m; }
    uint32_t up() const { uint32_t m = 0u; for (int i = 0; i < 24; i++) if (held[i] != held[0]) m |= 1u << i; return m; }   /* not as light 0, which is never pressed here */
    bool even() const { for (int i = 1; i < 24; i++) if (held[i] != held[0]) return false; return true; }
} g_c;

/* ---- time, TIM1, DMA ---- */
uint64_t g_t;                                   /* timer counts since the start, 10 ns */
uint32_t g_lat, g_buildUs = 60u;                /* interrupt delay in counts; CPU time per micros() call outside a frame */
uint32_t g_stallAt, g_stallN;                   /* DMA stands still from this bit of a frame, for so many periods */
uint32_t g_hclk = CFG_HCLK_HZ;
uint16_t g_sh1;                                 /* CH1 compare in force */
uint32_t g_pulse, g_badWidth, g_frames, g_badFrames, g_bitNo;
bool     g_inIrq, g_wasFrame;
uint64_t g_due2, g_due3;

void SimIntfcr::operator=(uint32_t v) { r_dma.INTFR &= ~v; }
void SimSwev::operator=(int) { g_sh1 = r_t1.CH1CVR; r_t1.CNT = 0u; }

void dma(uint8_t n)
{
    DMA_Channel_TypeDef &c = r_ch[n];
    if (!(c.CFGR & Dma::kEn) || c.CNTR.v == 0u) return;
    const uint32_t i = (c.CFGR & Dma::kMinc) ? c.CNTR.reload - c.CNTR.v : 0u;
    const uint32_t ms = (c.CFGR >> 10) & 3u, ps = (c.CFGR >> 8) & 3u;
    const uintptr_t m = c.MADDR + (i << ms), p = c.PADDR;
    if (c.CFGR & Dma::kDir) {
        const uint32_t v = ms == 0u ? *(uint8_t *)m : ms == 1u ? *(uint16_t *)m : *(uint32_t *)m;
        if (ps == 1u) *(volatile uint16_t *)p = (uint16_t)v; else *(volatile uint32_t *)p = v;
    } else {
        *(uint16_t *)m = (uint16_t) * (volatile uint32_t *)p;
    }
    c.CNTR.v = c.CNTR.v - 1u;
    if ((c.CFGR & 4u) && c.CNTR.v == c.CNTR.reload / 2u) r_dma.INTFR |= 5u << ((n - 1u) * 4u);
    if (c.CNTR.v == 0u) {
        r_dma.INTFR |= 3u << ((n - 1u) * 4u);
        if (c.CFGR & Dma::kCirc) c.CNTR.v = c.CNTR.reload;
    }
}

bool frameMode() { return (r_t1.CHCTLR1 & 0x70u) == 0x60u; }

void irqs()   /* one level: a handler runs when none is running and its delay is over */
{
    if (g_inIrq) return;
    const uint32_t f2 = r_dma.INTFR & 0xE0u;
    if ((r_ch[2].CFGR & Dma::kTcie) && (f2 & 0x20u)) {
        if (!g_due2) g_due2 = g_t + g_lat;
        if (g_t >= g_due2) { g_due2 = 0u; g_inIrq = true; DMA1_Channel2_IRQHandler(); g_inIrq = false;
            g_frames++; if (g_pulse != 576u || g_badWidth) g_badFrames++; g_pulse = g_badWidth = g_bitNo = 0u; }
    }
}

void advance(uint64_t n)   /* counts */
{
    const uint64_t end = g_t + n;
    while (g_t < end) {
        if (!(r_t1.CTLR1 & TIM_CEN)) { g_t += end - g_t < 100u ? end - g_t : 100u; irqs(); continue; }
        const uint32_t per = r_t1.ATRLR + 1u, c0 = r_t1.CNT;
        uint32_t step;
        if (frameMode()) {            /* whole bit periods; CNT is 0 here */
            const uint16_t w = g_sh1;
            if (w) {
                g_pulse++;
                if (w != 30u && w != 90u) g_badWidth++;
                g_c.bit(0u, g_t, w > 60u);
                g_c.last = g_t + w;
            }
            const bool still = g_bitNo >= g_stallAt && g_bitNo < g_stallAt + g_stallN;
            g_bitNo++;
            if (!still) {
                if (r_t1.DMAINTENR & TIM_CC1DE) dma(2u);
                if (r_t1.DMAINTENR & TIM_CC3DE) dma(6u);
            }
            g_t += per;
            g_sh1 = r_t1.CH1CVR;      /* update: the preload goes in force */
            irqs();
            continue;
        }
        /* scan: to the next of CC1, CC2, wrap */
        uint32_t next = per;
        if (c0 < r_t1.CH1CVR) next = r_t1.CH1CVR;
        else if (c0 < r_t1.CH2CVR) next = r_t1.CH2CVR;
        step = next - c0;
        if (g_t + step > end) { r_t1.CNT = (uint16_t)(c0 + (end - g_t)); g_t = end; irqs(); return; }
        const uint32_t lim = step > 500u ? 500u : step;   /* so a delayed interrupt runs near its time */
        g_t += lim;
        if (lim < step) { r_t1.CNT = (uint16_t)(c0 + lim); irqs(); continue; }
        r_t1.CNT = (uint16_t)(next == per ? 0u : next);
        if (next == r_t1.CH1CVR) { if (r_t1.DMAINTENR & TIM_CC1DE) dma(2u); if (r_t1.DMAINTENR & TIM_CC3DE) dma(6u); }
        else if (next == r_t1.CH2CVR && (r_t1.DMAINTENR & TIM_CC2DE)) dma(3u);
        irqs();
    }
}
uint32_t g_soft;   /* SOFT key touched: its column bits */
uint8_t g_group;   /* conversions of the ADC group that times the step of a look */
void runMs(uint32_t ms) { while (ms--) { advance(100000u); g_inIrq = true; Matrix::tick(); for (int i = 0; i < 40 && g_group != 0u; i++) { g_group = 0u; Matrix::groupDone(); } Matrix::lights(); g_inIrq = false; Matrix::task(); Power::task(); Link::task(); } }

/* ---- what the files above call ---- */
uint32_t millis() { return (uint32_t)(g_t / 100000u); }
uint32_t micros()
{
    if (g_inIrq && !Matrix::framing()) advance(g_buildUs * kCnt);   /* build() takes 121 us on the board: the scan goes on */
    return (uint32_t)(g_t / kCnt);
}
uint16_t pinMask(uint8_t p) { return (uint16_t)(1u << (p & 15u)); }
bool g_row1;       /* ROW1 is on */
void soft(uint32_t cols) { const uint32_t fell = cols & ~g_soft; g_soft = cols; r_gb.INDR = g_row1 ? 0xFFFFu & ~cols : 0xFFFFu; if (g_row1) r_ex.INTFR.v = r_ex.INTFR.v | fell; }
void pinMode(uint8_t p, uint8_t m) { if (p == PIN_KEY_ROW1) { g_row1 = m == OUTPUT_OPEN_DRAIN; r_gb.INDR = g_row1 ? 0xFFFFu & ~g_soft : 0xFFFFu; } }
void digitalWrite(uint8_t, uint8_t) {}
bool g_pwrKey;
int  digitalRead(uint8_t p) { return p == PA0 ? g_pwrKey : 1; }
void pinAlternate(uint8_t, bool) {}
namespace Hal { uint32_t irqDisable() { return 0u; } void irqRestore(uint32_t) {} int g_toLoader; void rebootToLoader() { g_toLoader++; } }
bool g_print; uint32_t g_keyLines;
namespace Debug {
void printf(const char *f, ...) { if (g_print) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); } }
void line(const char *tag, const char *, ...) { if (!strncmp(tag, "KEY", 3)) g_keyLines++; }
}
namespace Fmt { int format(char *, size_t, const char *, ...) { return 0; } }
uint32_t Clock::hclkHz() { return g_hclk; }
uint32_t Clock::pclk2Hz() { return g_hclk; }
bool g_hold;
void Pins::setPowerHold(bool on) { g_hold = on; }
bool Pins::powerHold() { return g_hold; }
static uint8_t g_bl; void Backlight::set(uint8_t v) { g_bl = v; }
uint8_t Backlight::level() { return g_bl; }
void Buzzer::tone(uint16_t, uint16_t) {} void Buzzer::volume(uint8_t) {} bool Buzzer::jingle(uint8_t) { return true; }
bool Fan::tempC10(int16_t &) { return false; } uint32_t Fan::rpm() { return 0u; } bool Fan::stalled() { return false; }
uint8_t Fan::duty() { return 0u; } void Fan::mode(uint8_t) {}
BKP_TypeDef r_bk;
uint32_t g_rtcAdd = 1766730000u; bool g_rtcRuns = true;
bool Rtc::valid() { return true; } bool Rtc::running() { return g_rtcRuns; } uint32_t Rtc::epoch() { return g_rtcAdd + millis() / 1000u; } void Rtc::set(uint32_t) {}
Hal::Reset g_reset = Hal::Reset::PowerOn; Hal::Reset Hal::resetCause() { return g_reset; }
bool Sense::running() { return true; } bool Sense::ready() { return true; } void Sense::group(uint8_t n, bool) { g_group = n; } uint32_t Sense::inMv() { return 23400u; } uint32_t Sense::outMv() { return 23400u; }
Sense::Input g_input = Sense::Input::Good; Sense::Input Sense::input() { return g_input; }

/* ---- the H417 side ---- */
typedef std::vector<uint8_t> Bytes;
Bytes frame(uint8_t type, Bytes p)
{
    Bytes f = {0xA5u, (uint8_t)(p.size() + 1u), type};
    f.insert(f.end(), p.begin(), p.end());
    uint16_t c = 0xFFFFu;
    for (size_t i = 1u; i < f.size(); i++) { c ^= (uint16_t)(f[i] << 8); for (int b = 0; b < 8; b++) c = (uint16_t)(c & 0x8000u ? c << 1 ^ 0x1021u : c << 1); }
    f.push_back((uint8_t)c); f.push_back((uint8_t)(c >> 8));
    return f;
}
void rx(const Bytes &b)   /* the bytes land by DMA, then the line goes idle */
{
    DMA_Channel_TypeDef &c = r_ch[5];
    for (uint8_t v : b) {
        ((uint8_t *)(uintptr_t)c.MADDR)[c.CNTR.reload - c.CNTR.v] = v;
        c.CNTR.v = c.CNTR.v - 1u; if (!c.CNTR.v) c.CNTR.v = c.CNTR.reload;
        advance(1000u);
    }
    r_u1.STATR |= USART_STATR_IDLE; g_inIrq = true; USART1_IRQHandler(); g_inIrq = false; r_u1.STATR &= ~USART_STATR_IDLE;
}
const Bytes kPing = frame(7u, {}), kGood = frame(6u, {1u}), kHello = frame(1u, {2u, 0u});
void ping(uint32_t ms) { for (uint32_t t = 0u; t < ms; t += 1000u) { rx(kPing); runMs(ms - t < 1000u ? ms - t : 1000u); } }
uint32_t rnd(uint32_t n) { static uint32_t x = 12345u; x = x * 1664525u + 1013904223u; return (uint32_t)(((uint64_t)x * n) >> 32); }

int g_fail;
void check(bool ok, const char *what) { printf("  %-4s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) g_fail++; }
constexpr uint32_t kRows3 = 0x003FF8u;   /* lights 3 to 13: SOFT, 7 8 9, 4 5 6 (order from FP.54, not checked on the board) */
bool oneRun(uint32_t dark) { while (dark && !(dark & 1u)) dark >>= 1; return dark && !(dark & (dark + 1u)); }
int  bits(uint32_t v) { int n = 0; for (; v; v &= v - 1u) n++; return n; }

int main()
{
    r_gb.INDR = 0xFFFFu;
    g_hold = true;
    for (auto &h : g_c.held) h = 0x123456u;   /* whatever they held */
    KeyLeds::begin(); Matrix::begin(); Power::begin(); Link::begin();
    runMs(50u); g_c.quiet(g_t);
    printf("1 start\n");
    check(g_c.lit() == 0u, "dark until the H417 is good");
    rx(kHello); rx(kGood); rx(frame(9u, {0u})); rx(frame(10u, {32u})); runMs(50u); g_c.quiet(g_t); check(g_c.lit() == 0xFFFFFFu && g_c.even() && (g_c.held[0] >> 8 & 0xFFu) == 12u && (g_c.held[0] >> 16) == 1u, "and after it: every key glows, 5 % orange");
    KeyLeds::show(KeyLeds::All);   /* every light on: the tests of the chain below */
    rx(kHello); rx(kGood); rx(frame(9u, {0u})); rx(frame(10u, {32u})); runMs(50u); g_c.quiet(g_t);
    const uint32_t orange = g_c.held[0];
    printf("  light 0 holds %06x (g r b), frames %u, bad %u\n", orange, g_frames, g_badFrames);
    check(orange == 0x031F00u && g_c.even() && g_badFrames == 0u, "24 lights, the same orange, every frame 576 good pulses");

    printf("2 menu: 10 minutes of random keys, a PING a second\n");
    uint32_t f0 = g_frames, downs = 0u;
    for (int s = 0; s < 600; s++) {
        rx(kPing);
        for (int k = 0; k < 4; k++) { const uint32_t c = 1u << (10u + rnd(5u)); soft(c); downs++; runMs(60u + rnd(60u)); soft(0u); runMs(260u + rnd(60u)); }
    }
    g_c.quiet(g_t);
    printf("  %u presses, %u key events, light frames sent %u\n", downs, g_keyLines, g_frames - f0);
    check(g_keyLines >= 2u * downs, "the scan saw every press and release");
    check(g_frames - f0 <= millis() / CFG_LED_REFRESH_MS + 1u && g_c.even(), "only the refresh twice a second, the lights stay");
    for (int i = 3; i <= 13; i++) g_c.held[i] = 0u;   /* three rows lose their colour, as on the board 12-27 */
    runMs(CFG_LED_REFRESH_MS + 20u); g_c.quiet(g_t);
    check(g_c.even() && g_c.lit() == 0xFFFFFFu, "three rows that went dark by themselves are back within 0.5 s");

    printf("3 settings frames lost, damaged, cut, merged, doubled, out of order, at any moment, interrupts up to 400 us late\n");
    uint32_t mixed = 0u, black = 0u, wrong = 0u; f0 = g_frames;
    for (int t = 0; t < 4000; t++) {
        g_lat = rnd(40000u);
        std::vector<Bytes> q = {frame(9u, {(uint8_t)(rnd(2u) ? 0u : 3u)}), frame(10u, {(uint8_t)(8u + rnd(200u))}), kGood, frame(9u, {0u}), kPing};
        for (int k = 0; k < 3; k++) std::swap(q[rnd(5u)], q[rnd(5u)]);
        Bytes line;
        for (Bytes &b : q) {
            switch (rnd(6u)) {
                case 0: continue;
                case 1: b[rnd((uint32_t)b.size())] ^= (uint8_t)(1u << rnd(8u)); break;
                case 2: b.resize(1u + rnd((uint32_t)b.size())); break;
                case 3: line.insert(line.end(), b.begin(), b.end()); break;
                default: break;
            }
            line.insert(line.end(), b.begin(), b.end());
            if (rnd(2u)) { rx(line); line.clear(); advance(rnd(300000u)); }
        }
        if (!line.empty()) rx(line);
        g_lat = 0u; runMs(25u); g_c.quiet(g_t);
        if (!g_c.even()) mixed++;
        if (g_c.lit() == 0u) black++;
        rx(kPing); 
    }
    wrong = g_badFrames;
    printf("  4000 rounds, %u light frames: %u not whole; rounds with unequal lights %u, all dark %u\n", g_frames - f0, wrong, mixed, black);
    check(mixed == 0u && wrong == 0u, "no link fault darkens some of the lights: all 24 or none");

    runMs(3500u); g_c.quiet(g_t);
    check(g_c.lit() == 0u, "link silent for 3 s: all 24 dark");
    rx(kPing); rx(kGood); runMs(20u); g_c.quiet(g_t);
    check(g_c.even() && g_c.lit() == 0xFFFFFFu, "link back: all 24 lit");

    printf("3b the screen while the main board swaps its firmware (STATE 4), said at an even and an odd millisecond\n");
    {
        uint32_t lost = 0u, stays = 0u;
        for (int k = 0; k < 20; k++) {
            rx(kGood); rx(frame(3u, {65u})); runMs(3u);
            while ((millis() & 1u) != (uint32_t)(k & 1)) runMs(1u);
            rx(frame(6u, {4u})); Link::task(); runMs(3u + (uint32_t)k);   /* the next pass comes within the same ms */
            for (int s = 0; s < 55; s++) { runMs(1000u); if (g_bl != 65u) { lost++; break; } }
            runMs(8000u); if (g_bl != 0u) stays++;
        }
        check(lost == 0u, "lit for 55 s without a frame, 20 of 20");
        check(stays == 0u, "dark after a minute");
        rx(kPing); rx(kGood); runMs(20u);
    }

    printf("4 themes: which leave a run of dark lights and the rest lit, at brightness 32\n");
    rx(kGood); rx(frame(10u, {32u}));
    for (uint8_t th = 0u; th < 12u; th++) {
        rx(frame(9u, {th})); runMs(40u);
        uint32_t n = 0u, some = 0u, rows3 = 0u, held = 0u, maxHeld = 0u, most = 0u, prev = 0xFFFFFFFFu;
        for (int k = 0; k < 600; k++) {
            if (k % 100 == 0) rx(kPing);
            runMs(10u); g_c.quiet(g_t);
            const uint32_t d = ~g_c.lit() & 0xFFFFFFu; n++;
            if (d && d != 0xFFFFFFu) some++;
            if ((uint32_t)bits(d) > most) most = bits(d);
            if ((d & kRows3) == kRows3 && bits(d) <= 14) rows3++;
            held = d == prev ? held + 10u : 0u; prev = d;
            if (d && d != 0xFFFFFFu && oneRun(d) && held > maxHeld) maxHeld = held;
        }
        printf("  theme %2u: some dark %3u %%, most dark %2u, lights 3-13 dark and the rest lit %u %%, one dark run stood %u ms at most\n",
               th, some * 100u / n, most, rows3 * 100u / n, maxHeld);
        if (rows3) g_fail++;
    }
    rx(frame(9u, {0u})); runMs(50u); g_c.quiet(g_t);

    printf("5 DMA standing still inside one frame (sleep, debugger)\n");
    uint32_t run = 0u, total = 0u;
    for (uint32_t at = 48u; at < 120u; at++) {
        g_stallAt = at; g_stallN = 264u; rx(frame(10u, {32u})); runMs(20u); g_c.quiet(g_t); g_stallN = 0u;
        const uint32_t d = ~g_c.lit() & 0xFFFFFFu; total++;
        if (bits(d) >= 9 && oneRun(d) && !(d >> 23)) run++;
    }
    printf("  330 us stop at bits 48 to 119: a dark run of 9 or more with lit lights after it in %u of %u\n", run, total);
    rx(frame(10u, {32u})); runMs(20u); g_c.quiet(g_t);
    check(g_c.even(), "the next frame puts it right");

    printf("6 the lights themselves lose their colour\n");
    for (int i = 3; i <= 13; i++) g_c.held[i] = 0u;   /* +5V dip at three rows */
    check(g_c.lit() == (0xFFFFFFu & ~kRows3), "supply dip at lights 3-13: exactly those dark");
    runMs(CFG_LED_REFRESH_MS + 20u); g_c.quiet(g_t); check(g_c.even() && g_c.lit() == 0xFFFFFFu, "back within 0.5 s");
    rx(frame(10u, {32u})); runMs(20u); g_c.quiet(g_t);
    check(g_c.even(), "`panel bright 32` puts it right");
    for (int k = 0; k < 11 * 24 + 5; k++) { g_c.bit(3u, g_t, false); g_t += 125u; }   /* short spikes on one link of the chain */
    runMs(1u); g_c.quiet(g_t);
    printf("  269 short spikes at light 3: lit %06x\n", g_c.lit());
    check(g_c.lit() == (0xFFFFFFu & ~kRows3), "spikes on the data link into light 3: exactly 3-13 dark");
    ping(600000u); g_c.quiet(g_t); check(g_c.even() && g_c.lit() == 0xFFFFFFu, "back by the refresh, and still lit 10 minutes later");
    rx(frame(10u, {32u})); runMs(20u); g_c.quiet(g_t);
    check(g_c.even(), "`panel bright 32` puts it right");
    char a0[] = "led", a1[] = "log"; char *av[] = {a0, a1};   /* what the unit would show; the old firmware has no log */
    f0 = g_frames; g_print = true; KeyLeds::cmds[0].fn(2u, av); g_print = false; runMs(50u);
    check(g_frames == f0, "`led log` sends no light frame");

    printf("6b `keylight`: orange at any contact\n");
    {
        KeyLeds::show(KeyLeds::Contact); runMs(20u); g_c.quiet(g_t); check(g_c.lit() == 0u, "nothing touched: all off");
        const uint32_t led[5] = {7u, 6u, 5u, 4u, 3u}; bool one = true, off = true;
        for (uint32_t c = 0u; c < 5u; c++) {   /* contact for one millisecond */
            soft(1u << (10u + c)); runMs(1u); soft(0u); runMs(2u); g_c.quiet(g_t);
            one = one && g_c.lit() == 1u << led[c]; runMs(CFG_LED_TOUCH_MS + 5u); g_c.quiet(g_t); off = off && g_c.lit() == 0u; runMs(300u); rx(kPing);
        }
        check(one, "one contact of 1 ms on SOFT1 to 5: only that light, within 3 ms"); check(off, "off again after it");
        soft(1u << 11u); runMs(1000u); g_c.quiet(g_t); check(g_c.lit() == 1u << 6u, "SOFT2 held 1 s: stays lit"); soft(0u); rx(kPing); runMs(400u);
        KeyLeds::show(KeyLeds::All); runMs(20u); g_c.quiet(g_t); check(g_c.lit() == 0xFFFFFFu, "switched off: all lit as before");
    }

    printf("6c the normal way: a glow, a key brighter while pressed\n");
    {
        KeyLeds::show(KeyLeds::Pressed); runMs(20u); g_c.quiet(g_t); const uint32_t glow = g_c.held[0]; check(g_c.even() && glow != 0u && (glow >> 8 & 0xFFu) * 2u < (orange >> 8 & 0xFFu), "nothing pressed: all glow, under half of pressed");
        rx(frame(10u, {128u})); runMs(40u); g_c.quiet(g_t); check(g_c.even() && g_c.held[0] == glow, "brightness 50 %: the same glow");
        rx(frame(10u, {128u, 0u})); runMs(40u); g_c.quiet(g_t); check(g_c.lit() == 0u, "rest 0 %: all dark"); soft(1u << 10u); runMs(5u); g_c.quiet(g_t); check(g_c.lit() == 1u << 7u && (g_c.held[7] >> 8 & 0xFFu) >= 126u, "and a pressed key at 50 %"); soft(0u); runMs(300u); rx(kPing);
        rx(frame(10u, {32u, 77u})); runMs(40u); g_c.quiet(g_t); check(g_c.even() && (g_c.held[0] >> 8 & 0xFFu) >= 75u && (g_c.held[0] >> 8 & 0xFFu) <= 77u, "rest 30 %, more than pressed: as set"); rx(frame(10u, {128u})); runMs(40u); g_c.quiet(g_t); check(g_c.held[0] == glow, "an older main board: the glow of 5 %");
        soft(1u << 10u); runMs(5u); g_c.quiet(g_t); check((g_c.held[7] >> 8 & 0xFFu) >= 126u, "and a pressed key at 50 %"); soft(0u); runMs(300u); rx(kPing); rx(frame(10u, {32u})); runMs(40u); g_c.quiet(g_t);
        const uint32_t led[5] = {7u, 6u, 5u, 4u, 3u}; bool own = true, off = true;
        for (uint32_t c = 0u; c < 5u; c++) {
            soft(1u << (10u + c)); runMs(3u); g_c.quiet(g_t); own = own && g_c.up() == 1u << led[c] && g_c.held[led[c]] == orange;
            runMs(700u); g_c.quiet(g_t); own = own && g_c.up() == 1u << led[c];
            soft(0u); runMs(CFG_KEY_SOFT_UP_MS + 5u); g_c.quiet(g_t); off = off && g_c.even() && g_c.held[0] == glow; rx(kPing);
        }
        check(own, "SOFT1 to 5: lit within 3 ms in the theme's colour, only that key, as long as it is down"); check(off, "back to the glow when let go");
        bool dark = true;
        for (uint8_t th = 0u; th < 12u; th++) { rx(frame(9u, {th})); rx(frame(10u, {200u})); runMs(40u); g_c.quiet(g_t); const uint32_t a = g_c.held[0]; runMs(400u); g_c.quiet(g_t); dark = dark && g_c.held[0] == a; }
        check(dark, "a theme with an effect: the glow stands still");
        rx(frame(10u, {32u})); rx(frame(9u, {4u})); soft(1u << 10u); runMs(5u); g_c.quiet(g_t); check(g_c.up() == 1u << 7u && (g_c.held[7] & 0xFFu) > (g_c.held[7] >> 16), "theme pulse: the key is blue"); soft(0u); runMs(300u);
        rx(frame(9u, {0u})); rx(frame(2u, {23u, 1u, 0x12u})); runMs(20u); g_c.quiet(g_t); check(g_c.up() == 1u << 23u, "a light the H417 sets on its own (OUTPUT) stays lit"); rx(frame(2u, {23u, 1u, 0u})); runMs(20u);
        runMs(3500u); soft(1u << 10u); runMs(5u); g_c.quiet(g_t); check(g_c.lit() == 1u << 7u, "H417 silent, the panel on: a pressed key is lit"); soft(0u); runMs(300u);
        rx(kPing); rx(kGood); runMs(20u); KeyLeds::begin(); check(KeyLeds::shows() == KeyLeds::Pressed, "the normal way after every start"); runMs(20u); rx(frame(9u, {0u}));
    }

    printf("7 a power cut by USB-C power delivery: RESUME through the real link and Power\n");
    /* the answer frame, taken from the send buffer the DMA was started on */
    const auto ask = [](uint8_t op) { rx(frame(0x0Eu, {op})); const uint8_t *t = (const uint8_t *)(uintptr_t)r_ch[4].MADDR; (void)t; return r_bk.DATAR4 != 0u; };
    const auto start = [](Hal::Reset why, uint32_t cutS, Sense::Input in) {   /* both boards without supply for cutS, then a start */
        g_hold = why == Hal::Reset::PowerOn ? false : g_hold; g_rtcAdd += cutS; g_reset = why; g_input = in; Power::begin(); runMs(300u); return Power::on();
    };
    const Sense::Input v5 = Sense::Input::Usb5V;
    if (Power::on()) { Power::key(1u, millis()); rx(frame(6u, {2u})); }
    check(!Power::on(), "key: off");
    Power::key(1u, millis()); check(Power::on() && g_hold, "key: on the moment it is down"); runMs(6000u); Power::key(2u, millis()); check(Power::on(), "held 6 s and let go: stays on");
    rx(kHello); Power::key(1u, millis()); check(Power::on(), "key: waits for the H417"); rx(frame(6u, {2u})); check(!Power::on(), "off at its answer, key still down"); Power::key(2u, millis()); runMs(100u); check(!Power::on(), "let go: stays off");
    Power::key(1u, millis()); Power::key(2u, millis()); Power::key(1u, millis()); runMs(3100u); check(!Power::on(), "no answer: off after 3 s"); Power::key(2u, millis()); Power::key(1u, millis()); Power::key(2u, millis());
    rx(kHello); check(Power::on(), "on before it");
    check(ask(1u), "our Hard Reset announced: marked");
    check(start(Hal::Reset::PowerOn, 1u, v5) && g_hold, "back 1 s later: on by itself");
    check(!r_bk.DATAR4, "mark gone");
    check(!ask(1u), "again at once: refused, stays on, no mark"); check(Power::on(), "still on");
    check(!start(Hal::Reset::PowerOn, 1u, v5) && !g_hold, "a cut nobody announced: off");
    (void)Power::press(millis()); g_rtcAdd += 100u; rx(kHello);
    check(ask(1u), "100 s later: marked"); check(!start(Hal::Reset::PowerOn, 6u, v5), "back 6 s later: off"); check(!r_bk.DATAR4, "mark gone");
    (void)Power::press(millis()); rx(kHello); (void)ask(1u); runMs(6000u); check(!r_bk.DATAR4, "no cut within 4 s: mark gone"); check(Power::on(), "still on");
    rx(kHello); (void)ask(1u); check(start(Hal::Reset::Watchdog, 0u, v5) && !r_bk.DATAR4, "watchdog reset: on as before it, mark gone");
    rx(kHello); (void)ask(1u); (void)Power::press(millis()); rx(frame(6u, {2u})); check(!Power::on() && !r_bk.DATAR4, "switched off by the key: mark gone");
    check(!start(Hal::Reset::PowerOn, 1u, v5), "and off after a cut");
    (void)Power::press(millis()); rx(kHello); (void)ask(1u); g_rtcRuns = false; check(!start(Hal::Reset::PowerOn, 1u, v5) , "clock not running: off so far"); runMs(1000u); check(!Power::on() && !r_bk.DATAR4, "and off for good, mark gone"); g_rtcRuns = true;
    (void)Power::press(millis()); rx(kHello); (void)ask(1u); check(!start(Hal::Reset::PowerOn, 1u, Sense::Input::None) && r_bk.DATAR4, "input not there yet: waits");
    check(start(Hal::Reset::PowerOn, 0u, v5), "the supply bounced: on at the second start");
    printf("a firmware update: STATE 4 locks every key\n");
    rx(kHello); rx(kGood); rx(frame(6u, {4u})); runMs(20u); const uint32_t keys0 = g_keyLines;
    check(Link::programming(), "STATE 4: locked");
    Power::key(1u, millis()); runMs(3200u); check(Power::on() && g_hold, "POWER pressed while it copies: stays on, also after the 3 s of a press");
    soft(1u << 11); runMs(80u); soft(0u); runMs(300u); check(g_keyLines == keys0, "a key pressed: nothing sent");
    runMs(12000u); Power::key(1u, millis()); runMs(3200u); check(Link::programming() && Power::on() && g_hold, "main board silent for 15 s, POWER again: stays on");
    rx(kHello); check(Link::programming(), "it talks again: still locked until it says so");
    rx(kGood); check(!Link::programming(), "STATE 1: free"); soft(1u << 11); runMs(80u); soft(0u); runMs(300u); check(g_keyLines > keys0, "a key works again");
    rx(frame(6u, {4u})); runMs(CFG_LINK_UPDATE_MS + 100u); check(!Link::programming(), "never heard again: free after 60 s"); Power::key(1u, millis()); runMs(3200u); check(!Power::on(), "and POWER switches off");
    (void)Power::press(millis()); rx(kHello); rx(kGood); rx(frame(6u, {4u})); runMs(5000u); rx(kHello);   /* it is back, and pings, but never says good */
    for (uint32_t k = 0u; k < CFG_LINK_UPDATE_MS / 900u + 2u; k++) { rx(kPing); runMs(900u); }
    check(!Link::programming(), "back and never good: free after 60 s");
    printf("new firmware on trial\n");
    r_bk.DATAR3 = 0xC101u; (void)start(Hal::Reset::Software, 0u, v5); if (!Power::on()) { (void)Power::press(millis()); }
    rx(kHello); rx(frame(6u, {4u})); runMs(900u); rx(kPing); runMs(20u); check(r_bk.DATAR3 == 0xC101u && !Hal::g_toLoader, "STATE 4, the H417 looks: still on trial");
    rx(kGood); runMs(20u); check(r_bk.DATAR3 == 0x600Du && !Hal::g_toLoader, "STATE 1: good");
    runMs(9000u); check(!Hal::g_toLoader, "H417 gone later: stays");
    r_bk.DATAR3 = 0xC201u; Power::begin(); runMs(9000u); check(!Hal::g_toLoader, "register was lost, no H417: stays");
    r_bk.DATAR3 = 0xC101u; Power::begin(); runMs(3500u); check(!Hal::g_toLoader, "no word for 3.5 s: waits"); runMs(700u); check(Hal::g_toLoader > 0, "for 4 s: back to the loader by itself");
    r_bk.DATAR3 = 0u;
    printf(g_fail ? "LEDS FAIL %d\n" : "LEDS PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
