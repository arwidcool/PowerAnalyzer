#include "system/DbgUart_v203.h"

#include <string.h>

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/Dma_v203.h"

static_assert((CFG_DBG_TX_RING & (CFG_DBG_TX_RING - 1u)) == 0u, "TX ring must be a power of 2");
static_assert((CFG_DBG_RX_RING & (CFG_DBG_RX_RING - 1u)) == 0u, "RX ring must be a power of 2");
static_assert(CFG_DMA_DBG_TX_CH == 1u && CFG_DMA_DBG_RX_CH == 8u, "UART4 DMA is fixed: TX ch1, RX ch8 (RM Table 11-5)");

#define DBG_USART UART4

namespace {

constexpr uint8_t kTx = CFG_DMA_DBG_TX_CH;
constexpr uint8_t kRx = CFG_DMA_DBG_RX_CH;

uint8_t           s_tx[CFG_DBG_TX_RING];
uint8_t           s_rx[CFG_DBG_RX_RING];
volatile uint32_t s_head;      /* written by write() only */
volatile uint32_t s_tail;      /* advanced by the DMA interrupt only */
volatile uint32_t s_chunk;     /* bytes in flight; 0 = DMA idle */
uint32_t          s_rd;        /* RX read index */
uint32_t          s_settleEnd;
uint32_t          s_baud;
volatile bool     s_held;
bool              s_open;
uint32_t          s_dropped;
volatile uint32_t s_sent;
uint32_t          s_pauseUs;   /* micros() at pauseTx() */

/* Starts the next contiguous piece. Called with interrupts off, or from the DMA interrupt. */
void kick()
{
    if (s_chunk != 0u || s_held || !s_open) {
        return;
    }
    const uint32_t used = s_head - s_tail;
    if (used == 0u) {
        return;
    }
    const uint32_t at  = s_tail & (CFG_DBG_TX_RING - 1u);
    uint32_t       len = CFG_DBG_TX_RING - at;   /* up to the end of the ring */
    if (len > used) {
        len = used;
    }
    s_chunk = len;
    Dma::go(kTx, &s_tx[at], (uint16_t)len);
}

uint32_t irqOff()
{
    uint32_t gie;
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    return gie;
}

void irqOn(uint32_t gie) { __asm volatile("csrw 0x800, %0" : : "r"(gie)); }

/* 16x oversampling: BRR = PCLK1 / baud, 12.4 fixed point, rounded. */
uint16_t brr(uint32_t pclk1, uint32_t baud) { return (uint16_t)((pclk1 + baud / 2u) / baud); }

}  // namespace

extern "C" void DMA1_Channel1_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel1_IRQHandler(void)
{
    if (DMA1->INTFR & Dma::tcif(kTx)) {
        DMA1->INTFCR = Dma::all(kTx);
        s_tail += s_chunk;
        s_sent += s_chunk;
        s_chunk = 0u;
        kick();
    }
}

/* Standby only: DMA stands still while the core sleeps, so a byte wakes it and it stays up for the rest (App::rest). */
volatile uint32_t s_rxAt;
extern "C" void UART4_IRQHandler(void) PA_IRQ;
extern "C" void UART4_IRQHandler(void)
{
    s_rxAt = millis();
    DBG_USART->CTLR1 &= (uint16_t)~USART_CTLR1_RXNEIE;   /* once: DMA takes the byte */
}

namespace DbgUart {

bool mayRest()
{
    if (!txIdle() || available() != 0 || millis() - s_rxAt < CFG_DBG_RX_AWAKE_MS) {
        return false;
    }
    DBG_USART->CTLR1 |= USART_CTLR1_RXNEIE;
    return true;
}

PA_COLD void begin(uint32_t baud, uint32_t settle_ms)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_UART4, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);
    AFIO->PCFR2 |= CFG_AFIO_PCFR2_USART4_RM0;   /* TX PA5, RX PB5 */
    pinAlternate(PIN_DEBUG_TX, true);
    pinMode(PIN_DEBUG_RX, INPUT_PULLUP);        /* idle high with H3 open */

    /* 8N1, no flow control, TX + RX. Registers written here, not by USART_Init() (it would also touch CK/CTS/RTS). */
    DBG_USART->CTLR2 = (uint16_t)(DBG_USART->CTLR2 & ~USART_CTLR2_STOP);
    DBG_USART->CTLR1 = (uint16_t)((DBG_USART->CTLR1 & ~(USART_CTLR1_M | USART_CTLR1_PCE | USART_CTLR1_PS |
                                                        USART_CTLR1_TE | USART_CTLR1_RE)) |
                                  USART_CTLR1_TE | USART_CTLR1_RE);
    DBG_USART->CTLR3 = (uint16_t)(DBG_USART->CTLR3 & ~(USART_CTLR3_RTSE | USART_CTLR3_CTSE));
    s_baud           = baud;
    DBG_USART->BRR   = brr(CFG_HSI_HZ, baud);   /* reset clock: PCLK1 = HSI until board/Clock switches */

    Dma::setup(kTx, &DBG_USART->DATAR, true, false, Dma::kPlLow, true);
    Dma::setup(kRx, &DBG_USART->DATAR, false, true, Dma::kPlMedium, false);
    s_rd = 0u;
    Dma::go(kRx, s_rx, CFG_DBG_RX_RING);
    NVIC_EnableIRQ(DMA1_Channel1_IRQn);
    NVIC_EnableIRQ(UART4_IRQn);

    DBG_USART->CTLR3 |= USART_CTLR3_DMAT | USART_CTLR3_DMAR;
    DBG_USART->CTLR1 |= USART_CTLR1_UE;

    s_settleEnd = millis() + settle_ms;
    s_held      = settle_ms != 0u;
    s_chunk     = 0u;
    s_open      = true;
    const uint32_t g = irqOff();
    kick();
    irqOn(g);
}

void end()
{
    s_open = false;
    Dma::stop(kTx);
    Dma::stop(kRx);
    s_tail  = s_head;   /* what was queued is gone with the port */
    s_chunk = 0u;
    DBG_USART->CTLR3 &= (uint16_t)~(USART_CTLR3_DMAT | USART_CTLR3_DMAR);
    DBG_USART->CTLR1 &= (uint16_t)~USART_CTLR1_UE;
}

size_t write(const char *s, size_t n)
{
    size_t i = 0u;
    for (size_t take; i < n; i += take) {   /* a few bytes at a time: interrupts wait for the copy */
        const size_t   left = n - i;
        const uint32_t g    = irqOff();
        const uint32_t free = CFG_DBG_TX_RING - (s_head - s_tail);
        const uint32_t at   = s_head & (CFG_DBG_TX_RING - 1u);
        take = left < CFG_DBG_COPY_MAX ? left : CFG_DBG_COPY_MAX;
        take = take < free ? take : free;
        take = take < CFG_DBG_TX_RING - at ? take : CFG_DBG_TX_RING - at;
        if (take == 0u) {
            s_dropped += (uint32_t)left;
            irqOn(g);
            break;
        }
        memcpy(&s_tx[at], s + i, take);
        s_head += (uint32_t)take;
        kick();
        irqOn(g);
    }
    return i;
}

void poll()
{
    if (s_held && (int32_t)(millis() - s_settleEnd) >= 0) {
        const uint32_t g = irqOff();
        s_held = false;
        kick();
        irqOn(g);
    }
}

bool txIdle()
{
    return s_head == s_tail && s_chunk == 0u && (DBG_USART->STATR & USART_STATR_TC) != 0u;   /* one read, no wait */
}

int available()
{
    const uint32_t wr = CFG_DBG_RX_RING - Dma::ch(kRx)->CNTR;
    return (int)((wr - s_rd) & (CFG_DBG_RX_RING - 1u));
}

int read()
{
    if (available() == 0) {
        return -1;
    }
    const uint8_t b = s_rx[s_rd];
    s_rd            = (s_rd + 1u) & (CFG_DBG_RX_RING - 1u);
    return b;
}

/* Clock switch without draining the ring: stop DMA requests, let what is already in the USART (DATAR + shift register,
 * two bytes at most) go out, change the divider, then let the DMA go on from where it stopped. No wait loop: the caller
 * polls txPaused() once per pass. Two byte times plus one: the ready flag is TXE and the time, not TC (TC is not cleared
 * by DMA writes, so a stale TC would say idle with a byte still in the shift register). */
void pauseTx()
{
    DBG_USART->CTLR3 &= (uint16_t)~USART_CTLR3_DMAT;
    s_pauseUs = micros();
}

bool txPaused()
{
    const uint32_t needUs = (3u * 10u * 1000000u + s_baud - 1u) / s_baud;
    return (DBG_USART->STATR & USART_STATR_TXE) != 0u && (micros() - s_pauseUs) >= needUs;
}

void rebaud(uint32_t pclk1_hz)
{
    DBG_USART->BRR = brr(pclk1_hz, s_baud);
    DBG_USART->CTLR3 |= USART_CTLR3_DMAT;   /* resume: the channel still holds its place and count */
}

uint32_t baud() { return s_baud; }
uint32_t dropped() { return s_dropped; }
uint32_t sent() { return s_sent; }

}  // namespace DbgUart
