/*
 * Lcd.h - the loader's progress screen on the ILI9488, part of Loader.cpp. Same bus and pins as v3f/LcdBus_h417.cpp:
 * FSMC bank 1, 8 bit, D/CX = A19, writes only (RM 40.4). No DMA: pictures of the texts and a bar. poll() does one short
 * piece a call: some screen rows, a text, a bar step. The pictures come with an update (tools/gen_loader_pics.py) and lie
 * beside its state in flash. None there: the whole screen in the firmware's fault colour, no text. Landscape as the firmware's screens, MADCTL MV + BGR (ILI9488 5.2.30).
 */

namespace Lcd {

constexpr uint16_t kFault = CFG_LCD_FAULT_RGB565, kGround = 0x0861u, kTrack = 0x2945u, kAccent = 0xFB40u;   /* display/Ui.h */
constexpr uint16_t kW = 480u, kH = 320u, kBarX = 60u, kBarY = 152u, kBarW = 360u, kBarH = 14u;

/* One row: command, bytes, wait after it in 10 ms */
const uint8_t kInit[] = {0x11, 0, 12,                       /* sleep out */
                         0x3A, 1, 0, 0x55, 0x36, 1, 0, 0x28,   /* 16 bit, landscape */
                         0xB1, 2, 0, CFG_LCD_FRMCTR1, CFG_LCD_RTNA, 0x20, 0, 0, 0x13, 0, 0};

enum Pic : uint8_t { kUpdating, kRestoring, kNo, kKeepOn, kConnect, kFirmware, kDigit0, kPercent = kDigit0 + 10, kPics };
struct Pics { uint32_t magic, crc; struct { uint16_t at, w; } p[kPics]; };
constexpr uint32_t kRows = 22u;

uint32_t       s_pics[FwState::kPicsBytes / 4u];   /* a copy: the state sector may be erased while they are shown */
uint8_t        s_step;        /* 0 off, 1 reset low, 2 reset wait, 3 script, 4 clear, 5 on: texts and bar */
uint8_t        s_at;          /* place in kInit; then the texts drawn */
uint16_t       s_row;
uint32_t       s_ms;
uint8_t        s_text[2];     /* title, line under the bar */
uint8_t        s_line;
bool           s_bar, s_have;
uint8_t        s_pct, s_shown;   /* wanted, drawn: 0xFF = nothing yet */

void cmd(uint8_t c) { *(volatile uint8_t *)CFG_LCD_CMD_ADDR = c; }
void dat(uint8_t v) { *(volatile uint8_t *)CFG_LCD_DATA_ADDR = v; }
void px(uint16_t c)
{
    dat((uint8_t)(c >> 8));
    dat((uint8_t)c);
}

void window(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    uint32_t at = x, n = w;
    for (uint8_t c = 0x2Au; c <= 0x2Bu; c++) {
        cmd(c);
        dat((uint8_t)(at >> 8));
        dat((uint8_t)at);
        dat((uint8_t)((at + n - 1u) >> 8));
        dat((uint8_t)(at + n - 1u));
        at = y;
        n  = h;
    }
    cmd(0x2Cu);
}

void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    if (w == 0u) {
        return;
    }
    window(x, y, w, h);
    for (uint32_t n = w * h; n; n--) {
        px(c);
    }
}

/* Picture k in four greys, 1 + 3 x bright of 31 at most, on the ground. Returns the x after it. */
uint32_t draw(uint32_t x, uint32_t y, uint32_t k, uint32_t bright)
{
    const uint8_t *b = (const uint8_t *)s_pics + ((const Pics *)s_pics)->p[k].at;
    const uint32_t w = ((const Pics *)s_pics)->p[k].w;
    window(x, y, w, kRows);
    for (uint32_t n = w * kRows; n;) {
        const uint32_t t = *b++, v = 1u + bright * (t >> 6);
        for (uint32_t i = 0; i <= (t & 63u) && n; i++, n--) {
            px((uint16_t)(v << 11 | v << 6 | v));
        }
    }
    return x + w;
}

/* The bus pins PD0 1 5 7 14 15 and PE3 7 8 9 10: alternate function 12, push-pull, medium speed (shared/PinSet.h). Whole
 * registers: nothing else is in use on these ports but the outputs of pinsSafe(), PD9, PD11 and PE0, which stay. */
constexpr uint32_t each(uint32_t pins, uint32_t width, uint32_t v, uint32_t rest = 0u)
{
    uint32_t r = 0;
    for (uint32_t i = 0; i < 32u / width; i++) {
        r |= ((pins >> i & 1u) != 0u ? v : rest) << (i * width);
    }
    return r;
}
constexpr uint32_t kPd = 0xC0A3u, kPe = 0x0788u, kCfg = (GPIO_Mode_AF_PP & 15u) | 1u;
static_assert(CFG_LCD_FSMC_AF == 12u, "below");

void pins()
{
    RCC->HB2PCENR |= RCC_HB2Periph_AFIO | RCC_HB2Periph_GPIOD | RCC_HB2Periph_GPIOE | RCC_HB2Periph_GPIOF;
    RCC->HBPCENR |= RCC_HBPeriph_FMC;
    output0(GPIOF, 13u);   /* TFT_RST */
    GPIOD->SPEED = each(kPd, 2, GPIO_Speed_Medium);
    GPIOE->SPEED = each(kPe, 2, GPIO_Speed_Medium);
    volatile uint32_t *const af = &AFIO->GPIOD_AFLR;   /* PD low, high, PE low, high */
    af[0] = each(kPd & 255u, 4, 12u);
    af[1] = each(kPd >> 8, 4, 12u);
    af[2] = each(kPe & 255u, 4, 12u);
    af[3] = each(kPe >> 8, 4, 12u);
    GPIOD->CFGLR = each(kPd & 255u, 4, kCfg, 4u);
    GPIOD->CFGHR = (each(kPd >> 8, 4, kCfg, 4u) & ~0xF0F0u) | 0x1010u;   /* PD9, PD11 */
    GPIOE->CFGLR = (each(kPe & 255u, 4, kCfg, 4u) & ~0xFu) | 1u;         /* PE0 */
    GPIOE->CFGHR = each(kPe >> 8, 4, kCfg, 4u);
    /* 70 MHz: 2 + 2 HCLK = 28 ns each, over the ILI9488's 15 ns (17.4.1) */
    FMC_Bank1->BTCR[1]  = 1u << 20 | 1u << 16 | 2u << 8 | 2u;
    FMC_Bank1E->BWTR[0] = 2u << 8 | 2u;
    FMC_Bank1->BTCR[0]  = 1u << 31 | FMC_WriteOperation_Enable | 1u;   /* on, 8-bit SRAM, writes */
    output0(GPIOF, 12u);   /* OE_BUF */
}

void show(uint8_t title, uint8_t line, bool bar)
{
    const Pics &p = *(const Pics *)(kFlash + BOOT_STATE_ADDR + FwState::kPicsAt);
    if (s_step == 0u) {
        s_step = 1;
        s_have = dualFlash() && p.magic == FwState::kPicsMagic &&
                 p.crc == crc(BOOT_STATE_ADDR + FwState::kPicsAt + 8u, FwState::kPicsBytes - 8u);
        if (s_have) {
            copy((uint8_t *)s_pics, (const uint8_t *)&p, FwState::kPicsBytes);
        }
    } else if (s_step == 5u) {
        s_step = 4;   /* a new text on a screen that is on: cleared first */
    }
    s_text[0] = title;
    s_text[1] = line;
    s_bar     = bar;
    s_shown   = 0xFFu;
    s_line    = 0;
    s_row     = 0;
}

void poll()
{
    const uint32_t ms = s_msNow;
    switch (s_step) {
    case 1:
        pins();
        s_ms   = ms;
        s_step = 2;
        s_at   = 0xFFu;
        break;
    case 2:
        if (s_at == 0xFFu && ms - s_ms >= 2u) {   /* tRW 10 us, 13.4 */
            GPIOF->BSHR = 1u << 13;
            s_at        = 0;
            s_ms        = ms + CFG_LCD_RESET_WAIT_MS + 5u;
            s_step      = 3;
        }
        break;
    case 3:
        if ((int32_t)(ms - s_ms) < 0) {
            break;
        }
        if (s_at == sizeof(kInit)) {
            s_step = 4;
            break;
        }
        cmd(kInit[s_at]);
        for (uint8_t i = 0; i < kInit[s_at + 1u]; i++) {
            dat(kInit[s_at + 3u + i]);
        }
        s_ms = ms + 10u * kInit[s_at + 2u];
        s_at = (uint8_t)(s_at + 3u + kInit[s_at + 1u]);
        break;
    case 4:
        fill(0, s_row, kW, 4u, s_have ? kGround : kFault);
        s_row = (uint16_t)(s_row + 4u);
        if (s_row == kH) {
            fill(kBarX, kBarY, s_bar ? kBarW : 0u, kBarH, kTrack);
            s_step = 5;
        }
        break;
    case 5:
        if (s_line < 2u) {
            if (s_have) {
                const uint32_t x = draw(kBarX, s_line ? 222u : 106u, s_text[s_line], s_line ? 5u : 10u);
                if (s_line == 0u) {
                    (void)draw(x + 7u, 106u, kFirmware, 10u);
                }
            }
            if (++s_line == 2u) {
                cmd(0x29u);   /* on: the first thing seen is the finished picture */
            }
        } else if (s_bar && s_pct != s_shown) {
            const uint32_t from = s_shown == 0xFFu ? 0u : s_shown * kBarW / 100u, to = s_pct * kBarW / 100u;
            fill(kBarX + from, kBarY, to > from ? to - from : 0u, kBarH, kAccent);
            s_shown = s_pct;
            if (!s_have) {
                break;
            }
            uint32_t x = kBarX;
            for (uint32_t d = s_pct >= 100u ? 100u : s_pct >= 10u ? 10u : 1u; d; d /= 10u) {
                x = draw(x, 176u, kDigit0 + s_pct / d % 10u, 10u);
            }
            (void)draw(x, 176u, kPercent, 10u);
        }
        break;
    default:
        break;
    }
}

}  // namespace Lcd
