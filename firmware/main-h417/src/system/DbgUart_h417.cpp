#if defined(CH32H417) && defined(Core_V5F)

#include "pa_irq.h"
#include "system/DbgUart_h417.h"

#include <string.h>

#include "board_config.h"
#include "board_pins.h"
#include "system/Arduino_h417.h"
#include "system/Dma_h417.h"
#include "pa_cold.h"

static_assert((CFG_DBG_TX_RING & (CFG_DBG_TX_RING - 1u)) == 0u, "TX ring must be a power of 2");
static_assert((CFG_DBG_RX_RING & (CFG_DBG_RX_RING - 1u)) == 0u, "RX ring must be a power of 2");
static_assert(CFG_UART_BAUD_OK(CFG_DEBUG_BAUD), "debug baud: BRR or error out of range at this HCLK");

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
volatile bool     s_held;
volatile bool     s_claim;     /* a raw frame owns the port: the ring waits */
volatile bool     s_raw;       /* the piece in flight is raw, not ring bytes */
bool              s_open;
uint32_t          s_dropped;
volatile uint32_t s_sent;

/* Starts the next contiguous piece. Called with interrupts off, or from the DMA interrupt. */
void kick()
{
    if (s_chunk != 0u || s_held || s_claim || !s_open) {
        return;
    }
    const uint32_t used = s_head - s_tail;
    if (used == 0u) {
        return;
    }
    const uint32_t at  = s_tail & (CFG_DBG_TX_RING - 1u);
    uint32_t       len = CFG_DBG_TX_RING - at;          /* up to the end of the ring */
    if (len > used) {
        len = used;
    }
    if (len > 0xFFFFu) {
        len = 0xFFFFu;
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

}  // namespace

extern "C" void DMA1_Channel1_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel1_IRQHandler(void)
{
    static_assert(CFG_DMA_DBG_TX_CH == 1u, "handler name follows the TX channel");
    if (DMA1->INTFR & Dma::tcif(kTx)) {
        DMA1->INTFCR = Dma::all(kTx);
        if (!s_raw) {
            s_tail += s_chunk;
        }
        s_raw = false;
        s_sent += s_chunk;
        s_chunk = 0u;
        kick();
    }
}

namespace DbgUart {

PA_COLD void begin(uint32_t baud, uint32_t settle_ms)
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART7, ENABLE);
    pinAlternate(PIN_DBG_TX, DBG_AF, GPIO_Mode_AF_PP, GPIO_Speed_High);
    pinAlternate(PIN_DBG_RX, DBG_AF, GPIO_Mode_IN_FLOATING, GPIO_Speed_High);

    /* 8N1, no flow control, TX + RX. Registers written here, not by USART_Init(): the SDK computes the divider in 64 bits
     * (__udivdi3, flash budget). USART7 runs on HCLK (RM 3.3.1 Figure 3-2), 16x oversampling: BRR = HCLK / baud,
     * 12.4 fixed point, rounded (the same value USART_Init writes: 868 at 115200). */
    DBG_USART->CTLR2 = (uint16_t)(DBG_USART->CTLR2 & ~USART_CTLR2_STOP);
    DBG_USART->CTLR1 = (uint16_t)((DBG_USART->CTLR1 & ~(USART_CTLR1_M | USART_CTLR1_PCE | USART_CTLR1_PS |
                                                        USART_CTLR1_TE | USART_CTLR1_RE)) |
                                  USART_CTLR1_TE | USART_CTLR1_RE);
    DBG_USART->CTLR3 = (uint16_t)(DBG_USART->CTLR3 & ~(USART_CTLR3_RTSE | USART_CTLR3_CTSE));
    DBG_USART->BRR   = (uint16_t)((CFG_HCLK_HZ + baud / 2u) / baud);

    Dma::setup(kTx, CFG_DMAREQ_USART7_TX, &DBG_USART->DATAR, true, false, DMA_Priority_Low, true);
    Dma::setup(kRx, CFG_DMAREQ_USART7_RX, &DBG_USART->DATAR, false, true, DMA_Priority_Medium, false);
    s_rd = 0u;
    Dma::go(kRx, s_rx, CFG_DBG_RX_RING);

    USART_DMACmd(DBG_USART, USART_DMAReq_Tx | USART_DMAReq_Rx, ENABLE);
    USART_Cmd(DBG_USART, ENABLE);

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
    s_open  = false;
    s_claim = false;
    s_raw   = false;
    Dma::stop(kTx);
    Dma::stop(kRx);
    s_tail  = s_head;   /* what was queued is gone with the port */
    s_chunk = 0u;
    USART_DMACmd(DBG_USART, USART_DMAReq_Tx | USART_DMAReq_Rx, DISABLE);
    USART_Cmd(DBG_USART, DISABLE);
}

size_t write(const char *s, size_t n)
{
    size_t i = 0u;
    for (size_t take; i < n; i += take) {   /* a few bytes at a time: the text can be in slow flash, and interrupts wait for the copy */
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
    return s_head == s_tail && s_chunk == 0u &&
           (USART_GetFlagStatus(DBG_USART, USART_FLAG_TC) != RESET);   /* one read, no wait */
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

bool claim()
{
    const uint32_t g  = irqOff();
    const bool     ok = s_open && !s_claim && s_chunk == 0u && s_head == s_tail;
    if (ok) {
        s_claim = true;
    }
    irqOn(g);
    return ok;
}

bool rawSend(const uint8_t *p, uint32_t n)
{
    const uint32_t g  = irqOff();
    const bool     ok = s_open && s_claim && s_chunk == 0u && n != 0u && n <= 0xFFFFu;
    if (ok) {
        s_raw   = true;
        s_chunk = n;
        Dma::go(kTx, p, (uint16_t)n);
    }
    irqOn(g);
    return ok;
}

bool rawIdle() { return s_chunk == 0u && (USART_GetFlagStatus(DBG_USART, USART_FLAG_TC) != RESET); }

void release()
{
    const uint32_t g = irqOff();
    s_claim          = false;
    kick();
    irqOn(g);
}

uint32_t dropped() { return s_dropped; }
uint32_t sent() { return s_sent; }
size_t   room() { return (size_t)(CFG_DBG_TX_RING - (s_head - s_tail)); }

}  // namespace DbgUart

#endif
