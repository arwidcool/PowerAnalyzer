#include "pa_irq.h"
#include "board/Spi2.h"
#include "system/Fmt.h"

#include <string.h>

#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Dma_h417.h"

#include "board_config.h"
#include "pa_age.h"
#include "board_faults.h"
#include "board_pins.h"
#include "system/Fault.h"
#include "pa_cold.h"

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
uint32_t          s_startUs;      /* when the current attempt started */
uint32_t          s_limitUs;      /* frame time at this SCK plus CFG_SPI2_MARGIN_US */
uint8_t           s_tries;        /* restarts of the current transfer */
uint32_t          s_recovered;    /* stalled attempts restarted (overrun or timeout) */
bool              s_faulted;      /* FAULT_SPI2 raised for the current transfer */
uint16_t          s_mode;         /* CTLR1 CPOL, CPHA, BR of the loaded transfer */

/* S12: lent to the acquisition */
volatile bool     s_lent;
volatile bool     s_slot;         /* the transfer goes through DacSlot */
Spi2::Hook        s_slotDone;
volatile bool     s_parked;       /* a transfer is loaded and waits for the lender to free the bus */
uint8_t           s_lenderCs;
Spi2::Hook        s_onPark;
Spi2::Hook volatile s_afterDone;  /* the lender's hook after a parked transfer completes */

/* One attempt of the loaded transfer: SPE off, stale RX byte and OVR cleared (read DATAR then STATR, RM SPI),
 * both channels reloaded, chip select down, SPE on. Called with the bus ours (s_busy). */
void kick()
{
    SPI2->CTLR1 &= ~SPI_CTLR1_SPE;
    Dma::stop(kRx);
    Dma::stop(kTx);
    (void)SPI2->DATAR;
    (void)SPI2->STATR;
    digitalWrite(s_cs, LOW);                           /* chip select framing, by the driver */
    Dma::go(kRx, s_rxb, s_n);
    Dma::go(kTx, s_txb, s_n);
    s_startUs = micros();
    SPI2->CTLR1 |= SPI_CTLR1_SPE;                      /* the TX request starts the clock */
}

/* Mode, clock and 8-bit frames for the loaded transfer, then the first attempt. SPE off first: CTLR1 changes only
 * then (RM SPI CTLR1). DFF cleared and both DMA requests on: the acquisition uses 16-bit frames and RX DMA only. */
void go()
{
    SPI2->CTLR1 &= ~SPI_CTLR1_SPE;
    SPI2->HSCR  = 0u;   /* the acquisition's HSRXEN off: BR n is HCLK / 2^(n+1) again (RM 23.4.10) */
    SPI2->CTLR1 = (uint16_t)((SPI2->CTLR1 & ~(SPI_CTLR1_CPOL | SPI_CTLR1_CPHA | SPI_CTLR1_BR | SPI_CTLR1_DFF)) | s_mode);
    SPI2->CTLR2 |= SPI_CTLR2_TXDMAEN | SPI_CTLR2_RXDMAEN;
    s_tries   = 0u;
    s_faulted = false;
    kick();
}

/* SPI2 kernel clock = HCLK: RM 3.3.1 Figure 3-2, every peripheral runs on HCLK after FPRE, whichever core drives
 * it. Not SystemCoreClock: that is the V5F core clock, 400 MHz. BR n gives HCLK / 2^(n+1) (RM SPI_CTLR1 BR[2:0]).
 * Smallest n at or under maxHz. */
constexpr uint32_t sckFor(uint32_t maxHz, uint16_t br = 0u)
{
    return (br < 7u && (CFG_HCLK_HZ >> (br + 1u)) > maxHz) ? sckFor(maxHz, (uint16_t)(br + 1u)) : CFG_HCLK_HZ >> (br + 1u);
}
static_assert(sckFor(CFG_DAC8551_MAX_HZ) <= CFG_DAC8551_MAX_HZ && CFG_DAC8551_MAX_HZ <= CFG_DAC8551_PART_MAX_HZ,
              "DAC8551 SCK over its limit");   /* 12.5 MHz at 100 and 200 MHz */
static_assert(sckFor(CFG_TPC51701_MAX_HZ) <= CFG_TPC51701_MAX_HZ && CFG_TPC51701_MAX_HZ <= CFG_TPC51701_PART_MAX_HZ,
              "TPC51701 SCK over its limit");

uint16_t brFor(uint32_t maxHz)
{
    const uint32_t pclk = CFG_HCLK_HZ;
    uint16_t       br   = 0u;
    while (br < 7u && (pclk >> (br + 1u)) > maxHz) {   /* 8 dividers at most: arithmetic, not a wait */
        br++;
    }
    return br;
}

PA_COLD void cmdSpi(uint8_t, char **)
{
    Debug::printf("  SPI2  %s%s  transfers %lu  errors %lu  recovered %lu\r\n", s_busy ? "busy" : "idle",
                  s_lent ? ", lent to acq" : "", (unsigned long)s_transfers, (unsigned long)s_errors,
                  (unsigned long)s_recovered);
}

}  // namespace

extern "C" void DMA1_Channel4_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel4_IRQHandler(void)
{
    static_assert(CFG_DMA_SPI2_RX_CH == 4u, "handler name follows the RX channel");
    const uint32_t f = DMA1->INTFR;
    if (s_slot) {
        if (f & Dma::tcif(kRx)) {
            Dma::stop(kRx);
            DMA1->INTFCR = Dma::all(kRx);
            s_slot = false;
            s_slotDone();
            s_transfers++;
            s_busy = false;
            if (s_done) {
                s_done(s_rxb, s_n, s_ctx);
            }
        }
        return;
    }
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
        Spi2::Hook after = s_afterDone;   /* S12: a parked transfer is done, the lender takes the bus back */
        s_afterDone      = nullptr;
        if (after) {
            after();
        }
    }
}

namespace Spi2 {

PA_COLD Ladder::Status begin()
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

PA_COLD Ladder::Status verify(char *detail, size_t n)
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
    if (s_lent && dev.cs == s_lenderCs) {
        s_busy = false;   /* the lender's own device: it reads through the lender while lent */
        return false;
    }
    memcpy(s_txb, tx, n);
    s_n    = n;
    s_cs   = dev.cs;
    s_done = done;
    s_ctx  = ctx;
    s_mode = (uint16_t)((dev.cpol ? SPI_CTLR1_CPOL : 0u) | (dev.cpha ? SPI_CTLR1_CPHA : 0u) |
                        (uint16_t)(brFor(dev.maxHz) << 3));
    s_tries   = 0u;   /* here too: a write through DacSlot never comes by go() */
    s_faulted = false;
    s_limitUs = (uint32_t)n * 8u * 1000000u / sckHz(dev.maxHz) + CFG_SPI2_MARGIN_US;
    if (s_lent) {
        s_parked = true;   /* S12: the lender frees the bus at a frame boundary, then runParked() */
        if (s_onPark) {
            s_onPark();
        }
        return true;
    }
    go();
    return true;
}

bool lend(Hook onPark, uint8_t lenderCs)
{
    if (!s_up) {
        return false;
    }
    uint32_t gie;
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    const bool ok = !s_busy && !s_lent;
    if (ok) {
        s_onPark   = onPark;
        s_lenderCs = lenderCs;
        s_parked   = false;
        s_lent     = true;
    }
    __asm volatile("csrw 0x800, %0" : : "r"(gie));
    return ok;
}

void unlend()
{
    s_lent   = false;
    s_onPark = nullptr;
    if (s_parked) {
        s_parked = false;
        go();   /* the lender has stopped its frames: the parked transfer goes now */
    }
}

bool lent() { return s_lent; }
bool parked() { return s_parked; }

const uint8_t *toSlot(Hook onDone)
{
    if (!s_parked || s_n != 3u) {
        return nullptr;
    }
    s_slotDone = onDone;
    s_startUs  = micros();
    s_parked   = false;
    s_slot     = true;
    return s_txb;
}

void slotBack()
{
    if (s_slot) {
        s_slot   = false;
        s_parked = true;
    }
}

bool inSlot() { return s_slot; }

bool claim()
{
    uint32_t gie;
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    const bool ok = !s_busy;
    s_busy        = true;
    __asm volatile("csrw 0x800, %0" : : "r"(gie));
    return ok;
}

void release() { s_busy = false; }

void runParked(Hook onDone)
{
    if (!s_parked) {
        return;
    }
    s_parked    = false;
    s_afterDone = onDone;
    go();
}

/* F27: a lost RX byte (SPI2 overrun, seen 12-14 after a flash: RX DMA one byte short, OVR set) left the bus busy
 * for good and froze the ADC and both DACs. Once per pass: a transfer past its frame time, or with OVR set, is
 * restarted whole (the device sees a fresh chip-select frame). After CFG_SPI2_RETRIES it raises FAULT_SPI2 and
 * keeps retrying, so a stall is never silent. No wait: a check of two flags and a time. */
void task()
{
    if (!s_busy || s_parked) {
        return;   /* parked: not started yet, the lender starts it */
    }
    const bool ovr  = !s_slot && (SPI2->STATR & SPI_STATR_OVR) != 0u;
    const bool late = usSince(s_startUs) > s_limitUs;
    if (!ovr && !late) {
        return;
    }
    __disable_irq();
    /* completing now: the ISR has it. Or a ramp step (TIM2) started a new transfer since the check above */
    const bool done = !s_busy || s_parked || (DMA1->INTFR & Dma::tcif(kRx)) != 0u ||
                      (!ovr && usSince(s_startUs) <= s_limitUs);
    if (!done && s_slot) {   /* its timers did not finish it: sent whole again */
        s_recovered++;
        s_tries++;
        slotBack();
        if (s_onPark) {
            s_onPark();
        }
    } else if (!done) {
        digitalWrite(s_cs, HIGH);                      /* end the broken frame */
        s_recovered++;
        s_tries++;
        kick();
    }
    __enable_irq();
    if (!done && s_tries > CFG_SPI2_RETRIES && !s_faulted) {
        s_faulted = true;
        s_errors++;
        Fault::raise(FAULT_SPI2, (uint16_t)(ovr ? 1u : 2u), faultRuntimeSeverity(FAULT_SPI2));
    }
}

uint32_t transfers() { return s_transfers; }
uint32_t recovered() { return s_recovered; }
uint32_t errors() { return s_errors; }
uint32_t sckHz(uint32_t maxHz) { return CFG_HCLK_HZ >> (brFor(maxHz) + 1u); }

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"spi", "SPI2 bus: state, transfers, errors", cmdSpi},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Spi2
