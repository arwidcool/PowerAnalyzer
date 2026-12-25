#include "LcdBus.h"
#include "v3f/LcdBus_h417.h"

#include "system/Arduino_h417.h"

#include "board_config.h"
#include "pa_cold.h"
#include "board_pins.h"
#include "shared_mailbox.hpp"

/*
 * FSMC bank 1 region 1 (NE1), SRAM type, mode 1, 8-bit, writes only (RM 40.4, Table 40-17/40-18).
 * data(): DMA2 ch1 in MEM2MEM mode (own controller since F27: on DMA1 it starved the V5F's SPI2 RX), DIR = read memory, PINC off, so every beat lands on CFG_LCD_DATA_ADDR.
 * 32-bit beats (CFG_LCD_DMA_WORDS): the FMC splits each HB word into 4 byte writes at ascending addresses
 * (RM 40.3, 8-bit width = HADDR[25:0]); A19 never changes, so all four are data. Byte 0 goes first: the
 * same order as byte beats. CNTR is 16-bit: longer transfers run as pieces, chained in the TC interrupt.
 */

static_assert(CFG_DMA_LCD_CH == 1u, "handler name follows the channel (DMA2)");
static_assert(CFG_LCD_DATAST > 0u, "RM mode 1: DATAST > 0");
constexpr uint32_t kHclkNs = 1000000000u / CFG_HCLK_HZ;
static_assert(1000000000u % CFG_HCLK_HZ == 0u, "whole ns per HCLK");
static_assert(CFG_LCD_ADDSET * kHclkNs >= 15u && CFG_LCD_DATAST * kHclkNs >= 15u && CFG_LCD_BYTE_NS >= 30u,
              "ILI9488 17.4.1: tcs >= 15, twrl >= 15, twc >= 30 ns");
static_assert(CFG_LCD_DATAST * kHclkNs >= 10u && (1u + CFG_LCD_ADDSET) * kHclkNs >= 15u,
              "ILI9488 17.4.1: tdst >= 10, twrh >= 15 ns");
static_assert(CFG_LCD_ADDSET <= 15u && CFG_LCD_DATAST <= 255u, "FMC_BTR ADDSET[3:0], DATAST[15:8]");
/* tdht: the FMC holds data 1 HCLK after NWE rises (RM Fig 40-4, no register for it): 10 ns at 100 MHz, 5 ns at 200,
 * under the ILI9488 10 ns. Only the PA_HCLK_200 build may pass with it, as a bench gate: 'lcd screen bars' and
 * 'anim' must show clean pixels (reports/CLK-200-report.md) [HW]. */
static_assert(kHclkNs >= CFG_LCD_TDHT_NS || PA_HCLK_200, "ILI9488 17.4.1: tdht >= 10 ns");
static_assert((CFG_LCD_DATA_ADDR - CFG_LCD_CMD_ADDR) == (1u << 19), "D/CX is FSMC_A19 on an 8-bit bus");

namespace {

constexpr uint32_t kTeLine = 1u << (PIN_TE & 15u);
static_assert((PIN_TE & 15u) >= 8u, "TE is on EXTI15_8");

/* DMA_CFGR bits (RM 10.4): EN 0, TCIE 1, TEIE 3, DIR 4, MINC 7, PSIZE 9:8, MSIZE 11:10, PL 13:12, MEM2MEM 14 */
/* PL 00 = low: MEM2MEM asks on every beat, so it must lose every arbitration to the request-driven channels (SPI2,
 * I2C4, USART7). A beat waits on the FSMC at most 4 bytes x CFG_LCD_BYTE_NS (200 ns at 50 ns), under one SPI2 byte at 12.5 MHz. */
constexpr uint32_t kCfgBase = DMA_CFGR1_TCIE | DMA_CFGR1_TEIE | DMA_CFGR1_DIR | DMA_CFGR1_MINC | DMA_CFGR1_MEM2MEM;
constexpr uint32_t kSize32 = DMA_CFGR1_PSIZE_1 | DMA_CFGR1_MSIZE_1;
constexpr uint32_t kTcif   = 2u << ((CFG_DMA_LCD_CH - 1u) * 4u);
constexpr uint32_t kTeif   = 8u << ((CFG_DMA_LCD_CH - 1u) * 4u);
constexpr uint32_t kAllF   = 15u << ((CFG_DMA_LCD_CH - 1u) * 4u);

volatile uint8_t *const kCmdReg = reinterpret_cast<volatile uint8_t *>(CFG_LCD_CMD_ADDR);

const uint8_t    *s_p;
volatile uint32_t s_left;
uint32_t          s_piece;
volatile bool     s_busy;
volatile uint32_t s_err;
volatile uint32_t s_bytes;
bool              s_up;

const uint8_t kBusPins[] = {PIN_D0, PIN_D1, PIN_D2, PIN_D3, PIN_D4, PIN_D5, PIN_D6, PIN_D7, PIN_WRX, PIN_CSX, PIN_D_CX};

/* Starts the next piece. From data() (channel idle) or the TC interrupt. */
void next()
{
    DMA_Channel_TypeDef *c = DMA2_Channel1;
    c->CFGR &= ~DMA_CFGR1_EN;
    DMA2->INTFCR = kAllF;
    const uint32_t mis = (uint32_t)(uintptr_t)s_p & 3u;
    uint32_t       cfg = kCfgBase;
    uint32_t       count;
    if (CFG_LCD_DMA_WORDS && mis == 0u && s_left >= 4u) {
        count   = s_left / 4u > 0xFFFFu ? 0xFFFFu : s_left / 4u;
        s_piece = count * 4u;
        cfg |= kSize32;
    } else {
        count = (CFG_LCD_DMA_WORDS && s_left >= 4u) ? 4u - mis : (s_left > 0xFFFFu ? 0xFFFFu : s_left);
        s_piece = count;
    }
    c->CFGR  = cfg;
    c->PADDR = CFG_LCD_DATA_ADDR;
    c->MADDR = (uint32_t)(uintptr_t)s_p;
    c->CNTR  = count;
    c->CFGR  = cfg | DMA_CFGR1_EN;
}

}  // namespace

extern "C" void DMA2_Channel1_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void DMA2_Channel1_IRQHandler(void)
{
    const uint32_t f = DMA2->INTFR;
    if ((f & (kTcif | kTeif)) == 0u) {
        return;
    }
    DMA2->INTFCR = kAllF;
    DMA2_Channel1->CFGR &= ~DMA_CFGR1_EN;
    if (f & kTeif) {                                   /* FSMC HB error: the DMA stopped the channel (RM 40.3) */
        s_err++;
        s_left = 0u;
        s_busy = false;
        return;
    }
    s_bytes += s_piece;
    s_p += s_piece;
    s_left -= s_piece;
    if (s_left != 0u) {
        next();
    } else {
        s_busy = false;
    }
}

namespace LcdBusH417 {

bool     up() { return s_up; }
uint32_t errors() { return s_err; }
uint32_t bytes() { return s_bytes; }

}  // namespace LcdBusH417

namespace LcdBus {

PA_COLD void begin()
{
    if (s_up) {
        return;
    }
    pinMode(PIN_TFT_RST, OUTPUT);
    digitalWrite(PIN_TFT_RST, LOW);                    /* RESET asserted until the driver releases it */

    RCC_HBPeriphClockCmd(RCC_HBPeriph_FMC | RCC_HBPeriph_DMA2, ENABLE);
    for (uint8_t i = 0; i < sizeof(kBusPins); i++) {
        pinAlternate(kBusPins[i], CFG_LCD_FSMC_AF, GPIO_Mode_AF_PP, GPIO_Speed_Medium);
    }

    FMC_NORSRAMTimingInitTypeDef t = {};
    t.FMC_AddressSetupTime      = CFG_LCD_ADDSET;
    t.FMC_AddressHoldTime       = 0u;
    t.FMC_DataSetupTime         = CFG_LCD_DATAST;
    t.FMC_BusTurnAroundDuration = CFG_LCD_BUSTURN;
    t.FMC_CLKDivision           = 1u;
    t.FMC_DataLatency           = 0u;
    t.FMC_AccessMode            = FMC_AccessMode_A;
    FMC_NORSRAMInitTypeDef b = {};
    b.FMC_Bank                  = FMC_Bank1_NORSRAM1;
    b.FMC_DataAddressMux        = FMC_DataAddressMux_Disable;
    b.FMC_MemoryType            = FMC_MemoryType_SRAM;
    b.FMC_MemoryDataWidth       = FMC_MemoryDataWidth_8b;
    b.FMC_BurstAccessMode       = FMC_BurstAccessMode_Disable;
    b.FMC_AsynchronousWait      = FMC_AsynchronousWait_Disable;
    b.FMC_WaitSignalPolarity    = FMC_WaitSignalPolarity_Low;
    b.FMC_WaitSignalActive      = FMC_WaitSignalActive_BeforeWaitState;
    b.FMC_WriteOperation        = FMC_WriteOperation_Enable;
    b.FMC_WaitSignal            = FMC_WaitSignal_Disable;
    b.FMC_ExtendedMode          = FMC_ExtendedMode_Disable;
    b.FMC_WriteBurst            = FMC_WriteBurst_Disable;
    b.FMC_CPSIZE                = FMC_CPSIZE_None;
    b.FMC_BMP                   = FMC_BMP_Mode0;
    b.FMC_ReadWriteTimingStruct = &t;
    b.FMC_WriteTimingStruct     = &t;
    FMC_NORSRAMInit(&b);                               /* also sets FMC_EN, BTCR[0] bit 31 */
    /* The write timing register counts even with extended mode off, against RM 40.5.6.1: its reset value, which
     * the init above leaves, adds a 15 HCLK pause to every byte (FP.35: 142.6 -> 67.6 ns per byte). */
    FMC_Bank1E->BWTR[0] = (CFG_LCD_DATAST << 8) | CFG_LCD_ADDSET;   /* BUSTURN 0, mode A */
    FMC_NORSRAMCmd(FMC_Bank1_NORSRAM1, ENABLE);

    DMA2_Channel1->CFGR = 0u;
    DMA2->INTFCR        = kAllF;
    /* MEM2MEM needs no request line: DMAMUX channel 7 is left alone (RM 10.2: "does not require a request"). */
    NVIC_EnableIRQ(DMA2_Channel1_IRQn);

    /* TE: panel push-pull output; pull-down keeps an unplugged cable quiet. Rising edge = start of V-blank.
     * EXTI15_8 is one interrupt for lines 8-15 and RDY_AD (line 9) is V5F's, so V5F owns that interrupt and counts
     * line 8 into g_mailbox.te (board/Ads1115.cpp). Here only the line is set up, before the wake: these are
     * read-modify-writes of shared AFIO and EXTI registers (DATA/DUAL_CORE.md). Never NVIC_EnableIRQ(EXTI15_8) here. */
    pinMode(PIN_TE, INPUT_PULLDOWN);
    GPIO_EXTILineConfig((uint8_t)(PIN_TE >> 4), (uint8_t)(PIN_TE & 15u));
    EXTI->FTENR &= ~kTeLine;
    EXTI->RTENR |= kTeLine;
    EXTI->INTFR  = kTeLine;
    EXTI->INTENR |= kTeLine;

    /* OE_BUF: the 4 nOE pins of the 74LVC16244A display buffer (netlist: D0-D7, WRX, CSX, D/CX, TFT_RST all pass
     * through it, 100 R arrays after it). Pull-up = buffer off. Enabled last, so the panel first sees CSX and WRX
     * high (FSMC idle) and RESET low. */
    pinMode(PIN_OE_BUF, OUTPUT);
    digitalWrite(PIN_OE_BUF, LOW);

    s_busy = false;
    s_left = 0u;
    s_up   = true;
}

void reset(bool asserted) { digitalWrite(PIN_TFT_RST, asserted ? LOW : HIGH); }

void cmd(uint8_t c)
{
    if (!s_up || s_busy) {                             /* a command inside a DMA stream would corrupt it */
        s_err++;
        return;
    }
    *kCmdReg = c;                                      /* one FSMC write cycle, D/CX low */
}

void data(const uint8_t *p, uint32_t n)
{
    if (!s_up || s_busy || n == 0u) {
        if (s_busy) {
            s_err++;
        }
        return;
    }
    s_p    = p;
    s_left = n;
    s_busy = true;
    next();
}

bool     busy() { return s_busy; }
uint32_t frames_te() { return g_mailbox.te; }   /* counted by V5F: one shared read per call */

}  // namespace LcdBus
