#include "display/Place.h"
#include "board/Display.h"

#include <stdlib.h>
#include <string.h>

#include "LcdBus.h"
#include "board/LcdBus_h417.h"
#include "display/Gfx.h"
#include "display/Ili9488.h"
#include "display/Shot.h"
#include "display/TestScreens.h"
#include "system/Arduino_h417.h"
#include "system/DbgUart_h417.h"
#include "system/Debug.h"

#include "board_config.h"
#include "board_pins.h"

static_assert(CFG_SHOT_CHUNK > 0u && CFG_SHOT_CHUNK <= 0xFFFFu, "one DMA piece: CNTR is 16-bit");
static_assert(CFG_LCD_ROTATION < 4u, "rotation 0..3");

namespace {

constexpr uint16_t kW = (CFG_LCD_ROTATION & 1u) ? CFG_LCD_H : CFG_LCD_W;   /* logical, after rotation */
constexpr uint16_t kH = (CFG_LCD_ROTATION & 1u) ? CFG_LCD_W : CFG_LCD_H;

/* Framebuffer: RGB565, 307200 B in V3F .bss, which is the 512 KB shared SRAM (DUAL_CORE.md 2): DMA reaches it. */
uint16_t s_fb[(uint32_t)CFG_LCD_W * CFG_LCD_H] __attribute__((aligned(4)));
uint8_t  s_line[2u * 3u * CFG_LCD_FLUSH_PX] __attribute__((aligned(4)));
Gfx      s_gfx;

const char *s_screen = "none";
uint8_t     s_bl     = 100u;
uint32_t    s_teT0, s_teN0, s_teMilliHz;

const Ili9488::Config kCfg = {CFG_LCD_W, CFG_LCD_H, CFG_LCD_ROTATION, CFG_LCD_BGR, CFG_LCD_INVERT, CFG_LCD_FRMCTR1,
                              CFG_LCD_RTNA, CFG_LCD_RESET_LOW_MS, CFG_LCD_RESET_WAIT_MS, CFG_LCD_SLPOUT_WAIT_MS};

/* Shot over the console UART: USART7 TX DMA (DMA1 ch1) straight from the framebuffer. */
LCD_CODE bool uClaim() { return DbgUart::claim(); }
LCD_CODE bool uSend(const uint8_t *p, uint32_t n) { return DbgUart::rawSend(p, n); }
LCD_CODE bool uIdle() { return DbgUart::rawIdle(); }
LCD_CODE void uRelease() { DbgUart::release(); }
const Shot::Transport kUart = {uClaim, uSend, uIdle, uRelease};

struct PinRow {
    uint8_t     pin;
    const char *net;
    uint8_t     af;   /* 0xFF = GPIO */
};
const PinRow kPins[] = {
    {PIN_D0, "D0", 12}, {PIN_D1, "D1", 12}, {PIN_D2, "D2", 12}, {PIN_D3, "D3", 12},   {PIN_D4, "D4", 12},
    {PIN_D5, "D5", 12}, {PIN_D6, "D6", 12}, {PIN_D7, "D7", 12}, {PIN_WRX, "WRX", 12}, {PIN_CSX, "CSX", 12},
    {PIN_D_CX, "D/CX", 12}, {PIN_TE, "TE", 0xFF}, {PIN_TFT_RST, "TFT_RST", 0xFF}, {PIN_OE_BUF, "OE_BUF", 0xFF},
};

LCD_CODE uint8_t afOf(uint8_t pin)
{
    const volatile uint32_t *r = &AFIO->GPIOA_AFLR + (pin >> 4) * 2u + ((pin & 15u) >= 8u ? 1u : 0u);
    return (uint8_t)((*r >> ((pin & 7u) * 4u)) & 15u);
}

LCD_CODE bool drawRefused()
{
    if (Shot::active()) {
        Debug::printf("  busy: shot running (%s)\r\n", Shot::stateName());
        return true;
    }
    return false;
}

LCD_CODE void cmdLcd(uint8_t argc, char **argv)
{
    const char *sub = argc > 1 ? argv[1] : "";
    if (strcmp(sub, "init") == 0) {
        if (s_gfx.flushing() || LcdBus::busy()) {
            Debug::printf("  busy: flush running, try again\r\n");
            return;
        }
        LcdBus::begin();
        Ili9488::begin(kCfg, millis());
        s_gfx.markAll();   /* the whole frame goes out once the panel is up */
        Debug::printf("  lcd init: reset, init script, then frame '%s'\r\n", s_screen);
        return;
    }
    if (strcmp(sub, "list") == 0) {
        for (uint8_t i = 0; i < TestScreens::kCount; i++) {
            Debug::printf("  %-6s %s\r\n", TestScreens::kScreens[i].name, TestScreens::kScreens[i].what);
        }
        return;
    }
    if (strcmp(sub, "screen") == 0) {
        const TestScreens::Screen *s = argc > 2 ? TestScreens::find(argv[2]) : nullptr;
        if (!s) {
            Debug::printf("  usage: lcd screen <name>  ('lcd list')\r\n");
            return;
        }
        if (drawRefused()) {
            return;
        }
        const uint32_t t0 = micros();
        s->draw(s_gfx);
        s_screen = s->name;
        Debug::printf("  screen %s drawn in %lu us%s\r\n", s->name, (unsigned long)(micros() - t0),
                      Ili9488::state() == Ili9488::State::Off ? ", panel off: 'lcd init'" : "");
        return;
    }
    if (strcmp(sub, "bl") == 0) {
        if (argc < 3) {
            Debug::printf("  bl %u %%\r\n", s_bl);
            return;
        }
        const long v = strtol(argv[2], nullptr, 10);
        if (v < 0 || v > 100) {
            Debug::printf("  usage: lcd bl <0-100>\r\n");
            return;
        }
        if (!Ili9488::brightness((uint8_t)v)) {
            Debug::printf("  panel not ready\r\n");
            return;
        }
        s_bl = (uint8_t)v;
        Debug::printf("  bl %u %%: panel 51h/53h. No backlight net on this board\r\n", s_bl);
        return;
    }
    if (strcmp(sub, "te") == 0) {
        Debug::printf("  TE %lu edges, %lu.%03lu Hz\r\n", (unsigned long)LcdBus::frames_te(),
                      (unsigned long)(s_teMilliHz / 1000u), (unsigned long)(s_teMilliHz % 1000u));
        return;
    }
    if (sub[0] != '\0') {
        Debug::printf("  usage: lcd [init|list|screen <name>|bl <0-100>|te]\r\n");
        return;
    }
    Debug::printf("  panel %s  MADCTL %02X  %ux%u  screen %s  flushes %lu  px %lu\r\n", Ili9488::stateName(),
                  Ili9488::madctl(), kW, kH, s_screen, (unsigned long)s_gfx.frames(),
                  (unsigned long)s_gfx.pixelsSent());
    Debug::printf("  bus %s  buffer %s  DMA bytes %lu  errors %lu  TE %lu\r\n", LcdBusH417::up() ? "up" : "off",
                  digitalRead(PIN_OE_BUF) ? "off" : "on",
                  (unsigned long)LcdBusH417::bytes(), (unsigned long)LcdBusH417::errors(),
                  (unsigned long)LcdBus::frames_te());
    for (uint8_t i = 0; i < sizeof(kPins) / sizeof(kPins[0]); i++) {
        const uint8_t m  = pinModeRead(kPins[i].pin);
        const bool    ok = kPins[i].af == 0xFF || !LcdBusH417::up() ||
                        (m == ALTERNATE && afOf(kPins[i].pin) == kPins[i].af);
        Debug::printf("  %-8s P%c%-2u %-10s AF%-2u %s\r\n", kPins[i].net, 'A' + (kPins[i].pin >> 4),
                      kPins[i].pin & 15u, pinModeName(m), afOf(kPins[i].pin), ok ? "ok" : "WRONG");
    }
}

LCD_CODE void cmdShot(uint8_t argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "stop") == 0) {
        Shot::cancel();
        Debug::printf("  shot stopped\r\n");
        return;
    }
    if (Shot::active()) {
        Debug::printf("  shot %s  %lu of %lu B\r\n", Shot::stateName(), (unsigned long)Shot::sent(),
                      (unsigned long)s_gfx.bytes());
        return;
    }
    if (!Shot::start(kUart, reinterpret_cast<const uint8_t *>(s_fb), s_gfx.bytes(), kW, kH, "RGB565",
                     CFG_SHOT_CHUNK)) {
        Debug::printf("  shot refused\r\n");
        return;
    }
    Debug::printf("  shot %ux%u RGB565 %lu B, screen %s\r\n", kW, kH, (unsigned long)s_gfx.bytes(), s_screen);
}

}  // namespace

namespace Display {

LCD_CODE void begin() { s_gfx.begin(s_fb, kW, kH, s_line, sizeof(s_line), CFG_LCD_BYTE_ORDER); }

LCD_CODE void task()
{
    const uint32_t now = millis();
    Ili9488::task(now);
    s_gfx.task();
    Shot::task();
    if (now - s_teT0 >= CFG_LCD_TE_RATE_MS) {
        const uint32_t n = LcdBus::frames_te();
        s_teMilliHz      = (n - s_teN0) * 1000000u / (now - s_teT0);
        s_teN0           = n;
        s_teT0           = now;
    }
}

const Console::Cmd cmds[] = {
    {"lcd", "display: lcd [init|list|screen <name>|bl <0-100>|te]", cmdLcd},
    {"shot", "frame to the PC: shot [stop]", cmdShot},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Display
