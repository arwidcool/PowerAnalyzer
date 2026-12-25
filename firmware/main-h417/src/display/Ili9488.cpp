#include "Place.h"
#include "Ili9488.h"

#include <string.h>

#include "LcdBus.h"
#include "pa_cold.h"

// Command numbers and parameters: ILI9488 datasheet V001, chapter 5 (section in each comment).
namespace {

enum : uint8_t {
    kSLPOUT  = 0x11,  // 5.2.13 Sleep OUT: 5 ms before the next command
    kNORON   = 0x13,  // 5.2.16 Normal Display Mode ON
    kINVOFF  = 0x20,  // 5.2.17 Display Inversion OFF
    kINVON   = 0x21,  // 5.2.18 Display Inversion ON
    kDISPON  = 0x29,  // 5.2.21 Display ON
    kCASET   = 0x2A,  // 5.2.22 Column Address Set: SC[15:0], EC[15:0]
    kPASET   = 0x2B,  // 5.2.23 Page Address Set: SP[15:0], EP[15:0]
    kRAMWR   = 0x2C,  // 5.2.24 Memory Write: pixel data follows until the next command
    kTEON    = 0x35,  // 5.2.29 Tearing Effect Line ON: 00h = V-blank only
    kMADCTL  = 0x36,  // 5.2.30 Memory Access Control: MY MX MV ML BGR MH
    kCOLMOD  = 0x3A,  // 5.2.34 Interface Pixel Format: DBI 101 = 16 bit (0x55, 2 bytes per pixel, 4.7.3.1 [I])
    kWRDISBV = 0x51,  // 5.2.39 Write Display Brightness
    kWRCTRLD = 0x53,  // 5.2.41 Write CTRL Display: BCTRL D5, BL D2
    kFRMCTR1 = 0xB1,  // 5.3.2 Frame Rate Control (normal mode): FRS/DIVA, RTNA
};

constexpr uint8_t kMY = 0x80, kMX = 0x40, kMV = 0x20, kBGR = 0x08;
// rotation 0..3: portrait, landscape, portrait 180, landscape 180 (panel mounting decides; bench check 'grid')
const uint8_t kRot[4] = {kMX, kMV, kMY, kMX | kMY | kMV};

constexpr uint8_t kMaxScript = 48;   // entries: cmd, n, wait lo, wait hi, n params
constexpr uint8_t kStepsPerPass = 16;

Ili9488::Config s_cfg;
Ili9488::State  s_state = Ili9488::State::Off;
uint8_t         s_script[kMaxScript];
uint8_t         s_len, s_pos;
uint32_t        s_until;
bool            s_wait;      // s_until is live
uint8_t         s_phase;     // 0 reset low, 1 reset wait, 2 script
uint8_t         s_madctl;

LCD_CODE void put(uint8_t c, uint8_t n, const uint8_t *p, uint16_t wait_ms)
{
    if (s_len + 4u + n > kMaxScript) {
        return;
    }
    uint8_t *e = &s_script[s_len];
    e[0] = c;
    e[1] = n;
    e[2] = (uint8_t)wait_ms;
    e[3] = (uint8_t)(wait_ms >> 8);
    if (n) {
        memcpy(&e[4], p, n);
    }
    s_len = (uint8_t)(s_len + 4u + n);
}

LCD_CODE void put1(uint8_t c, uint8_t v) { put(c, 1, &v, 0); }

LCD_CODE bool idle() { return s_state == Ili9488::State::Ready && !LcdBus::busy(); }

LCD_CODE void startScript(Ili9488::State st)
{
    s_pos   = 0;
    s_state = st;
}

LCD_CODE bool late(uint32_t now) { return !s_wait || (int32_t)(now - s_until) >= 0; }

}  // namespace

namespace Ili9488 {

PA_COLD void begin(const Config &c, uint32_t now_ms)
{
    s_cfg    = c;
    // scan: rows and columns as the panel refreshes them (no exchange, no mirror); display/Frame does the rotation
    s_madctl = (uint8_t)((c.scan ? 0u : kRot[c.rotation & 3u]) | (c.bgr ? kBGR : 0u));
    s_len    = 0;
    put(kSLPOUT, 0, nullptr, c.slpout_wait_ms);
    put1(kCOLMOD, 0x55);
    put1(kMADCTL, s_madctl);
    const uint8_t fr[2] = {c.frmctr1, c.rtna};
    put(kFRMCTR1, 2, fr, 0);
    put(c.invert ? kINVON : kINVOFF, 0, nullptr, 0);
    put1(kTEON, 0x00);
    put(kNORON, 0, nullptr, 0);
    put(kDISPON, 0, nullptr, 0);
    LcdBus::reset(true);
    s_until = now_ms + c.reset_low_ms;
    s_wait  = true;
    s_phase = 0;
    startScript(State::Init);
}

LCD_CODE void task(uint32_t now_ms)
{
    if (s_state == State::Off || s_state == State::Ready) {
        return;
    }
    if (s_phase == 0) {                       // tRW: RESX low >= 10 us
        if (!late(now_ms)) {
            return;
        }
        LcdBus::reset(false);
        s_until = now_ms + s_cfg.reset_wait_ms;   // tRT: 120 ms max before the first command
        s_phase = 1;
        return;
    }
    if (s_phase == 1) {
        if (!late(now_ms)) {
            return;
        }
        s_phase = 2;
    }
    for (uint8_t i = 0; i < kStepsPerPass; i++) {   // as many steps as the bus allows this pass
        if (LcdBus::busy() || !late(now_ms)) {
            return;
        }
        if (s_pos >= s_len) {
            s_state = State::Ready;
            return;
        }
        const uint8_t *e = &s_script[s_pos];
        LcdBus::cmd(e[0]);
        if (e[1]) {
            LcdBus::data(&e[4], e[1]);
        }
        const uint16_t w = (uint16_t)(e[2] | (e[3] << 8));
        s_until          = now_ms + w;
        s_wait           = w != 0u;
        s_pos   = (uint8_t)(s_pos + 4u + e[1]);
    }
}

LCD_CODE bool  ready() { return idle(); }
LCD_CODE State state() { return s_state == State::Ready && LcdBus::busy() ? State::Busy : s_state; }

LCD_CODE const char *stateName()
{
    static const char *const kN[4] = {"off", "init", "ready", "busy"};
    return kN[(uint8_t)state() & 3u];
}

LCD_CODE uint16_t width() { return (!s_cfg.scan && (s_cfg.rotation & 1u)) ? s_cfg.h : s_cfg.w; }
LCD_CODE uint16_t height() { return (!s_cfg.scan && (s_cfg.rotation & 1u)) ? s_cfg.w : s_cfg.h; }
LCD_CODE uint8_t  rotationMadctl(uint8_t rotation) { return kRot[rotation & 3u]; }
LCD_CODE bool     scripting() { return s_state == State::Busy; }
LCD_CODE uint8_t  madctl() { return s_madctl; }

LCD_CODE bool window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    if (!idle() || x1 >= width() || y1 >= height() || x0 > x1 || y0 > y1) {
        return false;
    }
    s_len = 0;
    const uint8_t ca[4] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
    const uint8_t pa[4] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1};
    put(kCASET, 4, ca, 0);
    put(kPASET, 4, pa, 0);
    put(kRAMWR, 0, nullptr, 0);
    s_phase = 2;
    s_wait  = false;
    startScript(State::Busy);
    task(0);
    return true;
}

LCD_CODE bool brightness(uint8_t pct)
{
    if (!idle()) {
        return false;
    }
    if (pct > 100u) {
        pct = 100u;
    }
    s_len = 0;
    put1(kWRDISBV, (uint8_t)((pct * 255u + 50u) / 100u));
    put1(kWRCTRLD, 0x24);                     // BCTRL 1, BL 1
    s_phase = 2;
    s_wait  = false;
    startScript(State::Busy);
    task(0);
    return true;
}

}  // namespace Ili9488
