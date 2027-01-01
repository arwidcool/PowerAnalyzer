#include "board/DigIo.h"

#include <string.h>

#include "board/Acq.h"
#include "board/DigMath.h"
#include "board/Logic.h"
#include "board/UsbPd.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"
#include "system/Dma2_h417.h"
#include "system/Fault.h"
#include "system/Fmt.h"

#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"

static_assert(PIN_IO0_CS == PE11 && PIN_IO1_SCK == PE12 && PIN_IO2_MISO == PE13 && PIN_IO3_MOSI == PE14 && PIN_IO4_SDA == PC1 &&
                  PIN_IO5_SCL == PB10 && PIN_IO6_TX == PA0 && PIN_IO7_RX == PA1, "SPI4, I2C2 and USART6 are on these pins only");

namespace {

using namespace DigIo;

constexpr uint8_t kA = CFG_DMA2_LOGIC_CH, kB = CFG_DMA2_LOGIC2_CH;
constexpr uint8_t kIo[8] = {PIN_IO0_CS, PIN_IO1_SCK, PIN_IO2_MISO, PIN_IO3_MOSI, PIN_IO4_SDA, PIN_IO5_SCL, PIN_IO6_TX, PIN_IO7_RX};
constexpr uint8_t kMask[4] = {0u, 0x0Fu, 0x30u, 0xC0u};
constexpr uint32_t kRxAt = 512u, kClkAt = 896u;   /* SPI, I2C: sent from the start of the listening buffer, received at 512. The clocks for a stuck bus */
constexpr uint16_t kClks = 18u;                   /* levels of SCL: nine clocks */
static_assert(kMaxBytes <= kRxAt && kRxAt + kMaxBytes <= kClkAt && kClkAt + kClks * 4u <= DigMath::Queue::kRing, "all fit");

PA_COLD_DATA const char kOff[]  = "Port is off";
PA_COLD_DATA const char kPin[]  = "the bus uses this pin";
PA_COLD_DATA const char kLate[] = "Timed out";
PA_COLD_DATA const char kLow[]  = "Bus held low";

Bus      s_bus = Bus::Off;
uint8_t  s_dir, s_out;
Uart     s_uart = {115200u, 8u, 'N', 1u};
Spi      s_spi  = {1000000u, 0u, false, 0u};
uint32_t s_i2c  = 100000u;

DigMath::Queue s_q;
uint32_t       s_bad;
uint32_t       s_lookUs, s_lapUs;   /* the last look at the ring, and the time one and a half rings take */
uint8_t        s_tx[kMaxBytes];   /* UART: the listening buffer is the receive ring */

/* the transfer: one at a time, kept until its owner took it */
enum class Job : uint8_t { None, Runs, Done };
Job         s_job;
Do          s_do;
const void *s_who;
Res         s_res;
uint16_t    s_nrx;
uint8_t     s_addr;
bool        s_wide;        /* SPI over HCLK / 8: 16 bits a DMA request. The block keeps one, and 160 ns of a byte is too short beside the stream [V] 12-28 */
uint16_t    s_last;        /* SPI: the odd byte behind the wide ones is still to come: its place + 1 */
uint32_t    s_t0, s_us;
uint32_t    s_seen[4];     /* scan: addresses that answered */
char        s_none[24];
uint32_t    s_faultWas[2];
uint32_t    s_lookMs;
uint32_t    s_freed;
/* CPU only, not zeroed: what is not counted is not read. The data RAM is short (net/Services.cpp s_webMsg) */
#define DIG_FAR __attribute__((section(".v5fmsg"), aligned(4)))
DIG_FAR Mark s_marks[kMarks];
DIG_FAR Got  s_got[kGot];      /* end: the queue's count of bytes behind the piece */
uint32_t     s_markN;
uint8_t      s_gotIn, s_gotOut;
static_assert((kMarks & (kMarks - 1u)) == 0u && (kGot & (kGot - 1u)) == 0u, "power of 2");
bool        s_clk, s_tried;   /* the clocks for a stuck bus run; they ran for this transfer */

struct I2cDma {
    void tx(uint16_t n)
    {
        Dma2::setup(kA, CFG_DMAREQ_I2C2_TX, &I2C2->DATAR, true, false, 1u, DMA_Priority_Low);
        Dma2::go(kA, Logic::buffer(), n);
    }
    void rx(uint16_t n)
    {
        Dma2::setup(kA, CFG_DMAREQ_I2C2_RX, &I2C2->DATAR, false, false, 1u, DMA_Priority_Low);
        Dma2::go(kA, Logic::buffer() + kRxAt, n);
    }
    uint32_t left() const { return Dma2::ch(kA)->CNTR; }
    void     stop() { Dma2::stop(kA); }
};
I2cDma                              s_dma;
DigMath::I2cJob<I2C_TypeDef, I2cDma> s_i2cJob;

inline void level(uint8_t pin, bool high) { pinPort(pin)->BSHR = high ? (uint32_t)pinMask(pin) : (uint32_t)pinMask(pin) << 16; }

/* These lines are set anew or go to a bus: a pulse that runs on one of them must not write its old level later */
PA_COLD void pulseOff(uint8_t mask)
{
    for (uint8_t i = 0u; i < 8u; i++) {
        if ((mask >> i & 1u) != 0u) {
            Logic::pinStop(&pinPort(kIo[i])->BSHR, pinMask(kIo[i]), (s_out >> i & 1u) != 0u);
        }
    }
}

PA_COLD void input(uint8_t i) { pinAlternate(kIo[i], 0u, GPIO_Mode_IN_FLOATING, GPIO_Speed_High); }

PA_COLD void markNew()
{
    s_marks[s_markN++ & (kMarks - 1u)] = {{Acq::place(), 0u, 0u, 0u}};
}
PA_COLD void markPart(uint8_t k) { s_marks[(s_markN - 1u) & (kMarks - 1u)].at[k] = Acq::place(); }

/* ---------------------------------------------------------------- the blocks */

PA_COLD void uartOn()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART6, ENABLE);
    USART6->CTLR1 = 0u;
    s_q.words = Logic::queue();
    s_q.clear();
    s_gotIn = s_gotOut = 0u;
    s_bad = 0u;
    const uint32_t div = DigMath::uartDiv(s_uart.baud);
    s_uart.baud        = DigMath::uartReal(div);
    s_lapUs            = (uint32_t)((uint64_t)DigMath::Queue::kRing * 3u / 2u * 9u * 1000000u / s_uart.baud);   /* 9 bits: the shortest frame */
    s_lookUs           = micros();
    USART6->BRR        = (uint16_t)div;
    USART6->CTLR2      = s_uart.stop == 2u ? USART_StopBits_2 : USART_StopBits_1;
    USART6->CTLR3      = USART_CTLR3_DMAT | USART_CTLR3_DMAR;
    /* the parity bit counts as one of the word: 7 and parity is a word of 8, 8 and parity one of 9 */
    const bool     par = s_uart.parity != 'N';
    const uint16_t len = s_uart.bits == 8u ? (par ? USART_WordLength_9b : USART_WordLength_8b) : (par ? USART_WordLength_8b : USART_WordLength_7b);
    const uint16_t p   = !par ? USART_Parity_No : s_uart.parity == 'E' ? USART_Parity_Even : USART_Parity_Odd;
    Dma2::setup(kB, CFG_DMAREQ_USART6_RX, &USART6->DATAR, false, true, 1u, DMA_Priority_Medium);
    Dma2::go(kB, Logic::buffer(), (uint16_t)DigMath::Queue::kRing);
    Dma2::setup(kA, CFG_DMAREQ_USART6_TX, &USART6->DATAR, true, false, 1u, DMA_Priority_Low);
    pinAlternate(PIN_IO7_RX, CFG_DIG_UART_AF, GPIO_Mode_IPU, GPIO_Speed_High);   /* nothing wired: idle, not noise */
    USART6->CTLR1 = (uint16_t)(len | p | USART_CTLR1_TE | USART_CTLR1_RE | USART_CTLR1_UE);
    pinAlternate(PIN_IO6_TX, CFG_DIG_UART_AF, GPIO_Mode_AF_PP, GPIO_Speed_High);
}

PA_COLD void spiOn()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_SPI4, ENABLE);
    const DigMath::SpiClock c = DigMath::spiClock(s_spi.hz);
    const uint8_t br = c.br;
    s_spi.hz         = c.real;
    s_wide           = c.fast;
    SPI4->CTLR1      = 0u;
    SPI4->CTLR2      = 0u;
    SPI4->HSCR       = c.fast ? SPI_HSCR_HSRXEN : 0u;
    SPI4->CTLR1      = (uint16_t)(SPI_CTLR1_MSTR | SPI_CTLR1_SSM | SPI_CTLR1_SSI | (uint16_t)(br << 3) | (s_spi.mode & 1u ? SPI_CTLR1_CPHA : 0u) |
                             (s_spi.mode & 2u ? SPI_CTLR1_CPOL : 0u) | (s_spi.lsb ? SPI_CTLR1_LSBFIRST : 0u) | (s_wide ? SPI_CTLR1_DFF : 0u));
    SPI4->CTLR1      = (uint16_t)(SPI4->CTLR1 | SPI_CTLR1_SPE);   /* the clock rests at its level before the pin drives it */
    if (s_spi.cs < 2u) {
        level(PIN_IO0_CS, s_spi.cs == 0u);
        pinMode(PIN_IO0_CS, OUTPUT);
    } else if ((s_dir & 1u) == 0u) {
        input(0u);
    }
    pinAlternate(PIN_IO2_MISO, CFG_DIG_SPI_AF, GPIO_Mode_IPU, GPIO_Speed_Very_High);
    pinAlternate(PIN_IO1_SCK, CFG_DIG_SPI_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);
    pinAlternate(PIN_IO3_MOSI, CFG_DIG_SPI_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);
}

PA_COLD void clocksOff()
{
    TIM5->DMAINTENR = (uint16_t)(TIM5->DMAINTENR & ~TIM_UDE);
    Dma2::stop(kA);
    s_clk = false;
}

PA_COLD void i2cOn()
{
    clocksOff();
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_I2C2, ENABLE);
    const DigMath::I2cClock c = DigMath::i2cClock(s_i2c, I2C_CKCFGR_FS, I2C_CKCFGR_DUTY, CFG_I2C_FREQ_MHZ);
    s_i2c        = c.real;
    I2C2->CTLR1  = I2C_CTLR1_SWRST;   /* lets go of both lines (RM 21.12.1) */
    I2C2->CTLR1  = 0u;
    I2C2->CTLR2  = (uint16_t)(CFG_I2C_FREQ_MHZ | I2C_CTLR2_DMAEN);
    I2C2->CKCFGR = c.ckcfgr;
    I2C2->RTR    = c.rtr;
    I2C2->CTLR1  = I2C_CTLR1_PE;
    pinAlternate(PIN_IO4_SDA, CFG_DIG_SDA_AF, GPIO_Mode_AF_OD, GPIO_Speed_High);   /* the level shifter has the pull-ups */
    pinAlternate(PIN_IO5_SCL, CFG_DIG_SCL_AF, GPIO_Mode_AF_OD, GPIO_Speed_High);
}

PA_COLD void blockOn()
{
    if (s_bus == Bus::Uart) {
        uartOn();
    } else if (s_bus == Bus::Spi) {
        spiOn();
    } else if (s_bus == Bus::I2c) {
        i2cOn();
    }
}

/* The pins first: a block switched off would let go of them at any level. A line that is an output stays one. */
PA_COLD void blockOff()
{
    for (uint8_t i = 0u; i < 8u; i++) {
        if ((kMask[(uint8_t)s_bus] & ~s_dir) >> i & 1u) {
            input(i);
        }
    }
    if (s_bus == Bus::Uart) {
        USART6->CTLR1 = 0u;
    } else if (s_bus == Bus::Spi) {
        SPI4->CTLR2 = 0u;
        SPI4->CTLR1 = 0u;
    } else if (s_bus == Bus::I2c) {
        clocksOff();
        I2C2->CTLR1 = 0u;
    }
    if (s_bus != Bus::Off) {
        Dma2::stop(kA);
        Dma2::stop(kB);
        if (s_bus != Bus::I2c) {
            (void)UsbPd::lendDma(kB, false);
        }
    }
    if (s_job == Job::Runs) {
        s_job = Job::Done;
        s_res = {-221, "the bus was switched off"};
    }
}

inline void active() { g_active = s_bus != Bus::Off || s_dir != 0u; }

/* ---------------------------------------------------------------- transfers */

PA_COLD void finish(int16_t code, const char *why)
{
    s_res = {code, why};
    s_job = Job::Done;
}

PA_COLD void noAnswer()
{
    Fmt::format(s_none, sizeof(s_none), "No answer from 0x%02X", (unsigned)s_addr);
    finish(-365, s_none);
}

/* the lines as they are now */
PA_COLD bool sdaLow() { return (GPIOC->INDR & pinMask(PIN_IO4_SDA)) == 0u; }
PA_COLD bool sclLow() { return (GPIOB->INDR & pinMask(PIN_IO5_SCL)) == 0u; }
PA_COLD bool heldLow() { return sdaLow() || sclLow(); }

/* A target that was cut off in a byte holds SDA until it has had its clocks (I2C specification 3.1.16). TIM5's update asks the DMA
 * for one level of SCL each: nine clocks of 50 us, none of them by the CPU. TIM5 itself runs on as it always does. */
PA_COLD void clocksOn()
{
    uint32_t *const t = reinterpret_cast<uint32_t *>(Logic::buffer() + kClkAt);
    for (uint16_t i = 0u; i < kClks; i++) {
        t[i] = (i & 1u) != 0u ? (uint32_t)pinMask(PIN_IO5_SCL) : (uint32_t)pinMask(PIN_IO5_SCL) << 16;
    }
    I2C2->CTLR1 = 0u;
    level(PIN_IO5_SCL, true);
    pinAlternate(PIN_IO5_SCL, 0u, GPIO_Mode_Out_OD, GPIO_Speed_High);
    Dma2::setup(kA, CFG_DMAREQ_TIM5_UP, &GPIOB->BSHR, true, false, 4u, DMA_Priority_Low);
    Dma2::go(kA, t, kClks);
    s_clk           = true;
    s_t0            = micros();
    TIM5->DMAINTENR = (uint16_t)(TIM5->DMAINTENR | TIM_UDE);
}

PA_COLD bool i2cFree() { return (I2C2->CTLR1 & (I2C_CTLR1_START | I2C_CTLR1_STOP)) == 0u && (I2C2->STAR2 & I2C_STAR2_BUSY) == 0u; }

PA_COLD void i2cLate()
{
    const bool low = heldLow();
    s_dma.stop();
    i2cOn();   /* the block starts anew */
    finish(-365, low ? kLow : kLate);
}

bool s_open;   /* I2C: the transfer is on the bus. Else it waits for the last STOP */

PA_COLD void i2cStep()
{
    if (s_clk) {
        if (Dma2::ch(kA)->CNTR != 0u) {
            return;
        }
        i2cOn();
        s_t0 = micros();
        if (heldLow()) {
            finish(-365, kLow);
        } else if (s_do == Do::Free) {
            finish(0, nullptr);
        }
        return;
    }
    if (!s_open) {
        if (i2cFree() && !heldLow()) {
            s_i2cJob.begin(*I2C2, s_addr, s_do == Do::Scan ? 0u : s_i2cJob.nw, s_do == Do::Scan ? 0u : s_i2cJob.nr);
            s_open = true;
            if (s_do == Do::I2c) {
                markNew();
            }
        } else if (!s_tried && micros() - s_t0 >= CFG_DIG_STUCK_US && sdaLow() && !sclLow()) {   /* nothing of this transfer went out yet */
            s_tried = true;
            s_freed++;
            clocksOn();
        }
        return;
    }
    const auto            was = s_i2cJob.st;
    const DigMath::I2cEnd e   = s_i2cJob.step(*I2C2, s_dma);
    if (s_do == Do::I2c && s_i2cJob.st != was) {
        using St = decltype(s_i2cJob)::St;
        if (s_i2cJob.st == St::Write) {
            markPart(1u);
        } else if (s_i2cJob.st == St::Start) {
            markPart(2u);
        } else if (s_i2cJob.st == St::Read) {
            markPart(3u);
        }
    }
    if (e == DigMath::I2cEnd::Runs) {
        return;
    }
    s_open = false;
    if (e == DigMath::I2cEnd::Bus) {
        i2cLate();
    } else if (s_do == Do::Scan) {
        if (e == DigMath::I2cEnd::Ok) {
            s_seen[s_addr >> 5] |= 1ul << (s_addr & 31u);
        }
        s_t0 = micros();
        if (++s_addr > CFG_DIG_SCAN_LAST) {
            finish(0, nullptr);
        }
    } else if (e == DigMath::I2cEnd::NoAnswer) {
        noAnswer();
    } else {
        finish(e == DigMath::I2cEnd::Ok ? (int16_t)0 : (int16_t)-365, e == DigMath::I2cEnd::Ok ? nullptr : "A byte was refused");
    }
}

/* 8 or 16 bits. Only with the block off (RM 23.4.1): the pin holds the clock at rest meanwhile. */
PA_COLD void spiBits(bool wide)
{
    level(PIN_IO1_SCK, (s_spi.mode & 2u) != 0u);
    pinMode(PIN_IO1_SCK, OUTPUT);
    SPI4->CTLR1 = (uint16_t)(SPI4->CTLR1 & ~SPI_CTLR1_SPE);
    SPI4->CTLR1 = (uint16_t)(wide ? SPI4->CTLR1 | SPI_CTLR1_DFF : SPI4->CTLR1 & ~SPI_CTLR1_DFF);
    SPI4->CTLR1 = (uint16_t)(SPI4->CTLR1 | SPI_CTLR1_SPE);
    pinAlternate(PIN_IO1_SCK, CFG_DIG_SPI_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);
}

/* from: the first byte. n: DMA requests */
PA_COLD void spiPart(uint16_t from, uint16_t n, uint8_t size)
{
    SPI4->CTLR2 = 0u;
    (void)(uint16_t)SPI4->DATAR;   /* with the next read: clears an old byte and an overrun (RM 23.4) */
    (void)(uint16_t)SPI4->STATR;
    Dma2::setup(kB, CFG_DMAREQ_SPI4_RX, &SPI4->DATAR, false, false, size, DMA_Priority_High);
    Dma2::setup(kA, CFG_DMAREQ_SPI4_TX, &SPI4->DATAR, true, false, size, DMA_Priority_Low);
    Dma2::go(kB, Logic::buffer() + kRxAt + from, n);
    Dma2::go(kA, Logic::buffer() + from, n);
    if (s_spi.cs < 2u) {
        level(PIN_IO0_CS, s_spi.cs == 1u);
    }
    SPI4->CTLR2 = SPI_CTLR2_RXDMAEN | SPI_CTLR2_TXDMAEN;
}

/* 16 bits, the high ones first: the first byte is the high one */
PA_COLD void swapped(uint8_t *b, uint16_t n)
{
    for (uint16_t i = 0u; !s_spi.lsb && i + 1u < n; i += 2u) {
        const uint8_t x = b[i];
        b[i]      = b[i + 1u];
        b[i + 1u] = x;
    }
}

PA_COLD void spiStep()
{
    if ((SPI4->STATR & SPI_STATR_BSY) != 0u) {
        return;
    }
    if (Dma2::ch(kB)->CNTR != 0u) {
        if (Dma2::ch(kA)->CNTR == 0u && (SPI4->STATR & (SPI_STATR_OVR | SPI_STATR_TXE)) == (SPI_STATR_OVR | SPI_STATR_TXE)) {   /* all out, not all in */
            blockOff();
            (void)UsbPd::lendDma(kB, true);
            blockOn();
            finish(-365, "Bytes lost");
        }
        return;
    }
    if (s_last != 0u) {
        const uint16_t at = (uint16_t)(s_last - 1u);
        s_last            = 0u;
        spiBits(false);
        spiPart(at, 1u, 1u);
        return;
    }
    if (s_spi.cs < 2u) {
        level(PIN_IO0_CS, s_spi.cs == 0u);
    }
    const bool lost = (SPI4->STATR & SPI_STATR_OVR) != 0u;
    SPI4->CTLR2 = 0u;
    if (s_wide) {
        swapped(Logic::buffer() + kRxAt, s_nrx);
        if ((SPI4->CTLR1 & SPI_CTLR1_DFF) == 0u) {
            spiBits(true);
        }
    }
    finish(lost ? (int16_t)-365 : (int16_t)0, lost ? "Bytes lost" : nullptr);
}

PA_COLD void spiGo(uint16_t n)
{
    s_last = 0u;
    markNew();
    if (!s_wide) {
        spiPart(0u, n, 1u);
        return;
    }
    swapped(Logic::buffer(), n);
    if (n == 1u) {
        spiBits(false);
        spiPart(0u, 1u, 1u);
        return;
    }
    s_last = (n & 1u) != 0u ? n : (uint16_t)0u;
    spiPart(0u, (uint16_t)(n / 2u), 2u);
}

PA_COLD void jobStep()
{
    if (s_bus == Bus::Spi) {
        spiStep();
    } else {
        i2cStep();
    }
    if (s_job == Job::Runs && micros() - s_t0 > s_us) {
        if (s_bus == Bus::I2c) {
            i2cLate();
        } else {
            blockOff();
            (void)UsbPd::lendDma(kB, true);   /* blockOff() gave it back */
            blockOn();
            finish(-365, kLate);
        }
    }
}

/* What the DMA stored goes into the queue. task() asks for it when enough is in the ring */
PA_COLD_SEC void uartStep()
{
    const uint16_t st = USART6->STATR;   /* with the DMA's next read of DATAR this clears them (RM 19.11.1) */
    if ((st & (USART_STATR_PE | USART_STATR_FE)) != 0u) {
        s_bad++;
    }
    const uint32_t f  = DMA2->INTFR, us = micros();
    const bool     late = us - s_lookUs > s_lapUs;
    s_lookUs          = us;
    DMA2->INTFCR      = f & ((4u | 2u) << ((kB - 1u) * 4u));
    const uint32_t in = s_q.in;
    s_q.drain(Logic::buffer(), (DigMath::Queue::kRing - Dma2::ch(kB)->CNTR) & (DigMath::Queue::kRing - 1u),
              (f & (4u << ((kB - 1u) * 4u))) != 0u, (f & Dma2::tcif(kB)) != 0u, s_uart.bits == 7u ? 0x7Fu : 0xFFu, late);
    if (s_q.in != in) {
        if ((uint8_t)(s_gotIn - s_gotOut) >= kGot) {   /* full: the newest piece grows */
            s_gotIn--;
        }
        s_got[s_gotIn++ & (kGot - 1u)] = {s_q.in, Acq::place()};
    }
}

PA_COLD void faultNow()
{
    const uint64_t live = Fault::live();
    s_faultWas[0]       = (uint32_t)live;
    s_faultWas[1]       = (uint32_t)(live >> 32);
}

/* A new fault, a trip among them: a target without supply must not be fed through its pins. */
PA_COLD void faultNew(const uint32_t (&now)[2])
{
    for (uint8_t c = 0u; c < 64u; c++) {
        if ((now[c >> 5] & ~s_faultWas[c >> 5]) >> (c & 31u) & 1u) {
            if (faultRuntimeSeverity(c) >= Fault::Error) {
                off();
                break;
            }
        }
    }
    s_faultWas[0] = now[0];
    s_faultWas[1] = now[1];
}

inline void faultLook()
{
    const uint64_t live   = Fault::live();
    const uint32_t now[2] = {(uint32_t)live, (uint32_t)(live >> 32)};
    if (now[0] != s_faultWas[0] || now[1] != s_faultWas[1]) {
        faultNew(now);
    }
}

}  // namespace

namespace DigIo {

bool g_active;

PA_COLD Bus mode() { return s_bus; }
PA_COLD uint8_t used() { return s_bus == Bus::Spi && s_spi.cs == 2u ? 0x0Eu : kMask[(uint8_t)s_bus]; }

PA_COLD Res mode(Bus b)
{
    if (b == s_bus) {
        return {0, nullptr};
    }
    if (b != Bus::Off && !Logic::enabled()) {
        return {-365, kOff};
    }
    blockOff();
    s_bus = Bus::Off;
    active();
    if (b == Bus::Off) {
        return {0, nullptr};
    }
    Logic::listen(LogicTap::Bus::Off);
    if (b != Bus::I2c && !UsbPd::lendDma(kB, true)) {
        return {-221, "not with the trigger on USB-C power"};
    }
    faultNow();
    s_bus = b;
    pulseOff(used());
    s_dir = (uint8_t)(s_dir & ~used());
    s_job = Job::None;
    blockOn();
    active();
    return {0, nullptr};
}

PA_COLD uint8_t dir() { return s_dir; }
PA_COLD uint8_t out() { return s_out; }

PA_COLD void out(uint8_t mask, uint8_t v)
{
    s_out = (uint8_t)((s_out & ~mask) | (v & mask));
    pulseOff(mask);
    for (uint8_t i = 0u; i < 8u; i++) {
        if ((mask & s_dir) >> i & 1u) {
            level(kIo[i], (s_out >> i & 1u) != 0u);
        }
    }
}

PA_COLD Res dir(uint8_t mask)
{
    if (mask != 0u && !Logic::enabled()) {
        return {-365, kOff};
    }
    if ((mask & (used() | LogicTap::mask(Logic::listening()))) != 0u) {
        return {-221, kPin};
    }
    if (s_dir == 0u && mask != 0u && s_bus == Bus::Off) {
        faultNow();
    }
    for (uint8_t i = 0u; i < 8u; i++) {
        const uint8_t b = (uint8_t)(1u << i);
        if ((mask & ~s_dir & b) != 0u) {
            level(kIo[i], (s_out & b) != 0u);   /* before the direction: no wrong level first */
            pinMode(kIo[i], OUTPUT);
        } else if ((s_dir & ~mask & b) != 0u) {
            input(i);
        }
    }
    s_dir = mask;
    active();
    return {0, nullptr};
}

PA_COLD Res pulse(uint8_t line, uint32_t us)
{
    if (!Logic::enabled()) {
        return {-365, kOff};
    }
    if ((s_dir >> line & 1u) == 0u) {
        return {-221, "the line is an input"};
    }
    const uint32_t hi = pinMask(kIo[line]), lo = hi << 16;
    const bool     up = (s_out >> line & 1u) != 0u;
    const char *const why = Logic::pinPulse(&pinPort(kIo[line])->BSHR, up ? lo : hi, up ? hi : lo, us);
    return {why != nullptr ? (int16_t)-221 : (int16_t)0, why};
}

PA_COLD const Uart &uart() { return s_uart; }
PA_COLD const Spi  &spi() { return s_spi; }
PA_COLD uint32_t    i2c() { return s_i2c; }

PA_COLD static void again(Bus b)   /* new settings on a bus in use */
{
    if (s_bus == b) {
        blockOff();
        if (b != Bus::I2c) {
            (void)UsbPd::lendDma(kB, true);
        }
        pulseOff(used());
        s_dir = (uint8_t)(s_dir & ~used());
        blockOn();
    }
}
PA_COLD void uart(const Uart &u)
{
    s_uart      = u;
    s_uart.baud = DigMath::uartReal(DigMath::uartDiv(u.baud));
    again(Bus::Uart);
}
PA_COLD void spi(const Spi &s)
{
    s_spi    = s;
    s_spi.hz = DigMath::spiClock(s.hz).real;
    again(Bus::Spi);
}
PA_COLD void i2c(uint32_t hz)
{
    s_i2c = DigMath::i2cClock(hz, I2C_CKCFGR_FS, I2C_CKCFGR_DUTY, CFG_I2C_FREQ_MHZ).real;
    again(Bus::I2c);
}

PA_COLD static Res ready(Bus b)
{
    static PA_COLD_DATA const char *const kNot[4] = {"", "mode is not SPI", "mode is not I2C", "mode is not UART"};
    if (!Logic::enabled()) {
        return {-365, kOff};
    }
    return s_bus != b ? Res{-221, kNot[(uint8_t)b]} : Res{0, nullptr};
}

PA_COLD Res start(const void *who, Do what, uint8_t addr, const uint8_t *tx, uint16_t nw, uint16_t nr)
{
    const Res r = ready(what == Do::Spi ? Bus::Spi : Bus::I2c);
    if (r.code != 0) {
        return r;
    }
    if (s_job != Job::None) {
        return {kWait, nullptr};
    }
    if (nw != 0u) {
        memcpy(Logic::buffer(), tx, nw);
    }
    s_who  = who;
    s_do   = what;
    s_job  = Job::Runs;
    s_open = false;
    s_tried = false;
    s_t0   = micros();
    s_nrx  = what == Do::Scan ? (uint16_t)sizeof(s_seen) : what == Do::Spi ? nw : nr;
    if (what == Do::Spi) {
        s_us = CFG_DIG_LATE_US;
        spiGo(nw);
        return {0, nullptr};
    }
    if (what == Do::Free) {
        s_us = CFG_DIG_LATE_US;
        clocksOn();
        return {0, nullptr};
    }
    memset(s_seen, 0, sizeof(s_seen));
    s_addr      = what == Do::Scan ? (uint8_t)CFG_DIG_SCAN_FIRST : addr;
    s_i2cJob.nw = nw;
    s_i2cJob.nr = nr;
    s_us        = CFG_DIG_LATE_US + (uint32_t)(nw + nr + 2u) * 9u * 4u * 1000u / (s_i2c / 1000u);   /* four times what the bytes take: a target may hold the clock */
    return {0, nullptr};
}

PA_COLD bool done(const void *who, Res &r, const uint8_t *&rx, uint16_t &n)
{
    if (s_who != who || s_job == Job::None) {
        r = {-221, "the bus was switched off"};
        n = 0u;
        return true;
    }
    if (s_job == Job::Runs) {
        return false;
    }
    r     = s_res;
    rx    = s_do == Do::Scan ? reinterpret_cast<const uint8_t *>(s_seen) : Logic::buffer() + kRxAt;
    n     = r.code == 0 ? s_nrx : (uint16_t)0u;
    s_job = Job::None;   /* its answer is written before another one starts */
    s_who = nullptr;
    return true;
}

/* Runs on to its end, so the bus is left as it should be; nobody waits for it. */
PA_COLD void drop(const void *who)
{
    if (s_who == who && who != nullptr) {
        s_who = nullptr;
        if (s_job == Job::Done) {
            s_job = Job::None;
        }
    }
}

PA_COLD uint32_t freed() { return s_freed; }
PA_COLD uint32_t run() { return Acq::runId(); }
PA_COLD uint32_t marks() { return s_markN; }
PA_COLD Mark     mark(uint32_t n) { return s_marks[(s_markN - 1u - n) & (kMarks - 1u)]; }

PA_COLD Res uartSend(const uint8_t *d, uint16_t n)
{
    const Res r = ready(Bus::Uart);
    if (r.code != 0) {
        return r;
    }
    if (Dma2::ch(kA)->CNTR != 0u) {
        return {kWait, nullptr};
    }
    memcpy(s_tx, d, n);
    Dma2::go(kA, s_tx, n);
    markNew();
    return {0, nullptr};
}

PA_COLD uint16_t uartTake(uint8_t *d, uint16_t max, uint32_t &lost, uint32_t &bad)
{
    if (s_bus == Bus::Uart) {
        uartStep();
    }
    const uint16_t n = s_q.take(d, max);
    lost     = s_q.lost;
    bad      = s_bad;
    s_q.lost = 0u;
    s_bad    = 0u;
    return n;
}

PA_COLD uint16_t uartTimed(uint8_t *d, uint16_t max, uint32_t &lost, uint32_t &bad, Got (&g)[kGot], uint8_t &n)
{
    if (s_bus == Bus::Uart) {
        uartStep();
    }
    uint32_t       at = s_q.out;
    const uint16_t m  = uartTake(d, max, lost, bad);
    n                 = 0u;
    while (s_gotOut != s_gotIn) {
        const Got &p = s_got[s_gotOut & (kGot - 1u)];
        if ((int32_t)(p.end - at) > 0) {
            const uint32_t end = (int32_t)(p.end - s_q.out) > 0 ? s_q.out : p.end;
            if (end != at) {
                g[n++] = {end - at, p.at};
                at     = end;
            }
            if (p.end != end) {
                break;   /* the rest of this piece the next time */
            }
        }
        s_gotOut++;
    }
    return m;
}

PA_COLD void giveCh8()
{
    if (s_bus == Bus::Spi || s_bus == Bus::Uart) {
        (void)mode(Bus::Off);
    }
}

PA_COLD void off()
{
    (void)mode(Bus::Off);
    (void)dir(0u);
    out(0xFFu, 0u);
}

/* What there is to do, the work itself in flash */
PA_COLD_SEC static void work()
{
    if (s_bus == Bus::Uart) {
        uartStep();
    } else if (s_job == Job::Runs) {
        jobStep();
    } else if (s_job == Job::Done && s_who == nullptr) {
        s_job = Job::None;
    }
    faultLook();
}

void task()
{
    const uint32_t now = millis();
    if (s_job != Job::None || ((0u - Dma2::ch(kB)->CNTR - s_q.rd) & (DigMath::Queue::kRing - 1u)) >= CFG_DIG_UART_FEW || now != s_lookMs) {
        s_lookMs = now;   /* once a ms at the least: line errors, faults */
        work();
    }
}

}  // namespace DigIo
