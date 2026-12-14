#include "board/Spi2.h"
#include "system/Fmt.h"

#include <string.h>

#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Dma_h417.h"

#include "board_config.h"
#include "board_pins.h"

namespace {

constexpr uint8_t kTx = CFG_DMA_SPI2_TX_CH;
constexpr uint8_t kRx = CFG_DMA_SPI2_RX_CH;

uint8_t           s_txb[CFG_SPI2_MAX_BYTES];
uint8_t           s_rxb[CFG_SPI2_MAX_BYTES];
volatile bool     s_busy;
uint8_t           s_n;
uint8_t           s_cs;
Spi2::DoneFn      s_done;
void             *s_ctx;
volatile uint32_t s_transfers;
volatile uint32_t s_errors;
bool              s_up;

/* SPI2 kernel clock = HCLK: RM 3.3.1 Figure 3-2, every peripheral runs on HCLK after FPRE, whichever core drives
 * it. Not SystemCoreClock: that is the V5F core clock, 400 MHz. BR n gives HCLK / 2^(n+1) (RM SPI_CTLR1 BR[2:0]).
 * Smallest n at or under maxHz. */
uint16_t brFor(uint32_t maxHz)
{
    const uint32_t pclk = CFG_HCLK_HZ;
    uint16_t       br   = 0u;
    while (br < 7u && (pclk >> (br + 1u)) > maxHz) {   /* 8 dividers at most: arithmetic, not a wait */
        br++;
    }
    return br;
}

void cmdSpi(uint8_t, char **)
{
    Debug::printf("  SPI2  %s  transfers %lu  errors %lu\r\n", s_busy ? "busy" : "idle",
                  (unsigned long)s_transfers, (unsigned long)s_errors);
}

}  // namespace

extern "C" void DMA1_Channel4_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void DMA1_Channel4_IRQHandler(void)
{
    static_assert(CFG_DMA_SPI2_RX_CH == 4u, "handler name follows the RX channel");
    const uint32_t f = DMA1->INTFR;
    if (f & (Dma::tcif(kRx) | Dma::teif(kRx))) {
        DMA1->INTFCR = Dma::all(kRx);
        Dma::stop(kRx);
        Dma::stop(kTx);
        digitalWrite(s_cs, HIGH);                      /* chip select up: the last bit is in */
        if (f & Dma::teif(kRx)) {
            s_errors++;
        }
        s_transfers++;
        s_busy = false;
        if (s_done) {
            s_done(s_rxb, s_n, s_ctx);
        }
    }
}

namespace Spi2 {

Ladder::Status begin()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_SPI2, ENABLE);
    pinAlternate(PIN_SCK, CFG_SPI2_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);
    pinAlternate(PIN_MOSI, CFG_SPI2_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);
    pinAlternate(PIN_MISO, CFG_SPI2_AF, GPIO_Mode_IN_FLOATING, GPIO_Speed_Very_High);

    SPI_InitTypeDef s;
    SPI_StructInit(&s);
    s.SPI_Direction         = SPI_Direction_2Lines_FullDuplex;
    s.SPI_Mode              = SPI_Mode_Master;
    s.SPI_DataSize          = SPI_DataSize_8b;
    s.SPI_CPOL              = SPI_CPOL_Low;
    s.SPI_CPHA              = SPI_CPHA_2Edge;
    s.SPI_NSS               = SPI_NSS_Soft;
    s.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_Mode7;   /* slowest until a device sets its own */
    s.SPI_FirstBit          = SPI_FirstBit_MSB;
    s.SPI_CRCPolynomial     = 7u;
    SPI_Init(SPI2, &s);
    SPI_NSSInternalSoftwareConfig(SPI2, SPI_NSSInternalSoft_Set);

    Dma::setup(kTx, CFG_DMAREQ_SPI2_TX, &SPI2->DATAR, true, false, DMA_Priority_High, false);
    Dma::setup(kRx, CFG_DMAREQ_SPI2_RX, &SPI2->DATAR, false, false, DMA_Priority_VeryHigh, true);
    DMA1_Channel4->CFGR |= DMA_CFGR1_TEIE;
    SPI_I2S_DMACmd(SPI2, SPI_I2S_DMAReq_Tx | SPI_I2S_DMAReq_Rx, ENABLE);
    s_up = true;
    return Ladder::OK;
}

Ladder::Status verify(char *detail, size_t n)
{
    const bool clk  = (RCC->HB1PCENR & RCC_HB1Periph_SPI2) != 0u;
    const bool mstr = (SPI2->CTLR1 & SPI_CTLR1_MSTR) != 0u;
    const bool dma  = (SPI2->CTLR2 & (SPI_CTLR2_TXDMAEN | SPI_CTLR2_RXDMAEN)) == (SPI_CTLR2_TXDMAEN | SPI_CTLR2_RXDMAEN);
    const bool sck  = pinModeRead(PIN_SCK) == ALTERNATE && pinModeRead(PIN_MOSI) == ALTERNATE;
    if (!clk || !mstr || !dma || !sck) {
        Fmt::format(detail, n, "SPI2 clk %u master %u dma %u pins %s", clk, mstr, dma, sck ? "AF" : "NOT AF");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "master, DMA1 ch%u/ch%u, %lu transfers %lu errors", kTx, kRx,
             (unsigned long)s_transfers, (unsigned long)s_errors);
    return s_errors ? Ladder::WARN : Ladder::OK;
}

bool busy() { return s_busy; }

bool start(const Device &dev, const uint8_t *tx, uint8_t n, DoneFn done, void *ctx)
{
    if (!s_up || n == 0u || n > CFG_SPI2_MAX_BYTES) {
        return false;
    }
    {
        uint32_t gie;
        __asm volatile("csrr %0, 0x800" : "=r"(gie));
        __disable_irq();
        const bool was = s_busy;
        s_busy         = true;
        __asm volatile("csrw 0x800, %0" : : "r"(gie));
        if (was) {
            return false;
        }
    }
    memcpy(s_txb, tx, n);
    s_n    = n;
    s_cs   = dev.cs;
    s_done = done;
    s_ctx  = ctx;

    /* Mode and clock may only change with SPE off (RM SPI CTLR1). The bus is idle here. */
    SPI2->CTLR1 &= ~SPI_CTLR1_SPE;
    uint16_t c = SPI2->CTLR1 & ~(SPI_CTLR1_CPOL | SPI_CTLR1_CPHA | SPI_CTLR1_BR);
    c |= (dev.cpol ? SPI_CTLR1_CPOL : 0u) | (dev.cpha ? SPI_CTLR1_CPHA : 0u) | (uint16_t)(brFor(dev.maxHz) << 3);
    SPI2->CTLR1 = c;
    (void)SPI2->DATAR;                                 /* drop a stale byte so RX counts only ours */

    digitalWrite(dev.cs, LOW);                         /* chip select framing, by the driver */
    Dma::go(kRx, s_rxb, n);
    Dma::go(kTx, s_txb, n);
    SPI2->CTLR1 |= SPI_CTLR1_SPE;                      /* the TX request starts the clock */
    return true;
}

uint32_t transfers() { return s_transfers; }
uint32_t errors() { return s_errors; }
uint32_t sckHz(uint32_t maxHz) { return CFG_HCLK_HZ >> (brFor(maxHz) + 1u); }

const Console::Cmd cmds[] = {
    {"spi", "SPI2 bus: state, transfers, errors", cmdSpi},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Spi2
