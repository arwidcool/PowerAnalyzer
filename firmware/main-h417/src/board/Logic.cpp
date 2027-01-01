#include "board/Logic.h"
#include "board/UsbPd.h"

#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "board/DigIo.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Dma2_h417.h"
#include "system/Fault.h"
#include "system/Fmt.h"
#include "system/Hal.h"

#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"

static_assert((CFG_TRIG_RING & (CFG_TRIG_RING - 1u)) == 0u, "trigger ring must be a power of 2");
static_assert(CFG_TRIG_FILTER_CLKS * 1000u / (CFG_HCLK_HZ / 1000000u) >= CFG_TRIG_FILTER_NS, "trigger filter too short");
static_assert(CFG_ACQ_TIM_HZ % 1000000u == 0u, "whole timer counts per us");

namespace {

constexpr uint8_t kCh = CFG_DMA2_TRIG_CH;
constexpr uint8_t kIo[8] = {PIN_IO0_CS, PIN_IO1_SCK, PIN_IO2_MISO, PIN_IO3_MOSI,
                            PIN_IO4_SDA, PIN_IO5_SCL, PIN_IO6_TX, PIN_IO7_RX};

enum class Trig : uint8_t { Off, In, OutArmed, Pin /* a pulse on D0 to D7 */ };

uint32_t s_ts[CFG_TRIG_RING];   /* DMA ring: TIM10 CH4 capture */
uint32_t s_tab;                 /* end of the pulse: the DMA writes it into the compare register */
uint32_t s_t0;
uint8_t  s_rd;
uint32_t s_tsWas;               /* the last edge taken. Another one in its place: the DMA has been round the ring */
uint32_t s_n, s_ovf, s_pulses;
uint32_t s_at[CFG_TRIG_KEEP], s_atN, s_atRun;   /* the same edges as sample numbers */
static_assert((CFG_TRIG_KEEP & (CFG_TRIG_KEEP - 1u)) == 0u, "power of 2");
Trig     s_mode;
bool     s_rise = true;
bool     s_logic;

/* ---------------------------------------------------------------- listening */

using LogicTap::Bus;
using LogicTap::kRaw;

static_assert(PIN_IO0_CS == PE11 && PIN_IO1_SCK == PE12 && PIN_IO2_MISO == PE13 && PIN_IO3_MOSI == PE14 && PIN_IO4_SDA == PC1 &&
                  PIN_IO5_SCL == PB10 && PIN_IO6_TX == PA0 && PIN_IO7_RX == PA1, "LogicTap.h takes the bits from these pins");
static_assert(CFG_LOGIC_CC3_CNT + CFG_ACQ_NS_CNT(100u) < CFG_ACQ_PERIOD_CNT, "both words in before the next period");
static_assert(CFG_USB_FRAME_SAMPLES % (2u * LogicTap::kStep) == 0u, "whole packed words in a frame");

constexpr uint8_t kA = CFG_DMA2_LOGIC_CH, kB = CFG_DMA2_LOGIC2_CH;
constexpr uint32_t kHt = 4u << ((kA - 1u) * 4u), kTe = 8u << ((kA - 1u) * 4u), kTeB = 8u << ((kB - 1u) * 4u);
constexpr uint8_t kMissed = 1u, kDmaErr = 2u, kSlip = 3u;   /* the fault's arg */

uint16_t s_raw[2][kRaw] __attribute__((aligned(4)));   /* the DMA writes them: DTCM. One piece: board/DigIo has it while a bus is driven */
#if defined(CH32H417)
__attribute__((section(".v5fmsg"), aligned(4)))   /* shared SRAM, CPU only: 64 words each 512 us, and read once a frame */
#endif
uint32_t s_lines[LogicTap::kWords];

LogicTap::Tap    s_tap = {s_raw[0], s_raw[1], s_lines, 0u, 0u, 0u, 0u, Bus::Off, false, false};
volatile uint8_t s_broke;     /* the interrupt gave up: why */
uint8_t          s_off;       /* looks in a row with the count off */
bool             s_ready;     /* the channels wait for their first request */
uint32_t         s_starts, s_breaks, s_with, s_without;

struct Crit {
    uint32_t m;
    Crit() : m(Hal::irqDisable()) {}
    ~Crit() { Hal::irqRestore(m); }
};

inline uint16_t requests() { return (uint16_t)(s_tap.bus == Bus::I2c ? TIM_CC2DE | TIM_CC3DE : TIM_CC3DE); }

/* ch8 is ours only while listening to I2C, else the USB-C receiver may have it (UsbPd::lendDma) */
inline void stopB()
{
    if (s_tap.bus == Bus::I2c) {
        Dma2::stop(kB);
    }
}

void tapOff()
{
    Crit c;
    TIM4->DMAINTENR = (uint16_t)(TIM4->DMAINTENR & ~(TIM_CC2DE | TIM_CC3DE));
    Dma2::stop(kA);
    stopB();
    s_tap.on = false;
    s_ready  = false;
    s_off    = 0u;
}

/* One try a pass, no waiting: the requests go on between two frames, so raw word 0 is that frame's. */
void tapOn()
{
    if (!s_ready) {
        if (s_tap.bus == Bus::I2c) {
            Dma2::go(kB, s_raw[1], kRaw);
        }
        Dma2::go(kA, s_raw[0], kRaw);
        s_ready = true;
    }
    Crit     c;
    uint32_t f, g, run;
    if (!Acq::nextFrame(f, run) || f % LogicTap::kStep != 0u) {
        return;
    }
    TIM4->INTFR     = (uint16_t)~(TIM_CC2IF | TIM_CC3IF);   /* write 0 clears: no stale request */
    TIM4->DMAINTENR = (uint16_t)(TIM4->DMAINTENR | requests());
    (void)TIM4->DMAINTENR;
    if (!Acq::nextFrame(g, run) || g != f) {   /* too late: a request may be out */
        tapOff();
        return;
    }
    LogicTap::start(s_tap, f, run);
    s_starts++;
}

/* The count of words against the acquisition's count of frames, exact, when early in a period. false = not equal now. */
bool inStep()
{
    Crit           c;
    const uint32_t a = Dma2::ch(kA)->CNTR, b = Dma2::ch(kB)->CNTR;
    uint32_t       f, run;
    if (!s_tap.on || !Acq::nextFrame(f, run) || run != s_tap.run) {
        return s_off == 0u;   /* no look possible now */
    }
    if (LogicTap::sampled(s_tap, a) == f && (s_tap.bus != Bus::I2c || a == b)) {
        s_tap.proven = true;
        s_off        = 0u;
        return true;
    }
    s_off++;   /* one is a word still on its way; it stays when a request was lost */
    return false;
}

PA_COLD void tapBroke()
{
    const uint8_t why = s_broke;
    tapOff();
    s_broke = 0u;
    s_breaks++;
    if (!Fault::isLive(FAULT_LOGIC)) {
        Fault::raise(FAULT_LOGIC, why, faultRuntimeSeverity(FAULT_LOGIC));
    }
}

/* hot: every main-loop pass while listening */
void tapTask()
{
    if (s_tap.on && !s_tap.proven) {
        (void)inStep();
    }
    if (s_tap.bus == Bus::I2c && (DMA2->INTFR & kTeB) != 0u) {
        s_broke = kDmaErr;
    } else if (s_off >= CFG_LOGIC_SLIPS) {
        s_broke = kSlip;
    }
    if (s_broke != 0u) {
        tapBroke();
    } else if (s_tap.on && s_tap.run != Acq::runId()) {
        tapOff();   /* a new run counts from 0 */
    }
    if (!s_tap.on && Acq::running()) {
        tapOn();
    }
}

/* The channels for a bus. Requests are off. */
PA_COLD void tapSetup(Bus b)
{
    GPIO_TypeDef *const port = b == Bus::Spi ? GPIOE : b == Bus::I2c ? GPIOC : GPIOA;
    /* over the display: ch1 is MEM2MEM at low and wins a tie (lower number), a request is lost at every redraw */
    Dma2::setup(kA, CFG_DMAREQ_TIM4_CH3, &port->INDR, false, true, 2u, DMA_Priority_Medium);
    if (b == Bus::I2c) {
        Dma2::setup(kB, CFG_DMAREQ_TIM4_CH2, &GPIOB->INDR, false, true, 2u, DMA_Priority_Medium);
        Dma2::ch(kB)->CFGR ^= DMA_CFGR1_PSIZE;   /* as below */
    }
    /* port registers are read as 32 bits (RM 9.3), the low half is stored: PSIZE from 1 (16 bits) to 2 */
    Dma2::ch(kA)->CFGR ^= DMA_CFGR1_PSIZE | DMA_CFGR1_HTIE | DMA_CFGR1_TCIE | DMA_CFGR1_TEIE;
    TIM4->CH2CVR_32 = CFG_LOGIC_CC2_CNT;
    TIM4->CH3CVR_32 = CFG_LOGIC_CC3_CNT;
    NVIC_EnableIRQ(DMA2_Channel7_IRQn);
}

/* the panel's trigger */
GPIO_TypeDef *s_ioPort;
uint32_t      s_ioMask, s_line;   /* s_line: EXTI line, 0 = none to use */
bool          s_armed, s_fired, s_want, s_last;

constexpr uint16_t kOcLow    = (uint16_t)(4u << 12);   /* OC4M 100: forced inactive */
constexpr uint16_t kOcToggle = (uint16_t)(3u << 12);   /* OC4M 011 */

PA_COLD void chan4(uint16_t hi)   /* CHCTLR2 high byte is channel 4, the low byte is channel 3 (Acq uses TIM9, not TIM10) */
{
    TIM10->CHCTLR2 = (uint16_t)((TIM10->CHCTLR2 & 0x00FFu) | hi);
}

volatile uint32_t *s_pinBshr;   /* Trig::Pin: the port, and the word that ends the pulse. The DMA reads it */
uint32_t      s_pinEnd;

/* Capture and compare off, DMA stopped, PF7 an input, the connector side drives the line. */
PA_COLD void off()
{
    TIM10->DMAINTENR = (uint16_t)(TIM10->DMAINTENR & ~TIM_CC4DE);
    TIM10->CCER      = (uint16_t)(TIM10->CCER & ~TIM_CC4E);
    if (s_mode == Trig::Pin) {
        *s_pinBshr = s_pinEnd;   /* cut short: the level comes back all the same */
    }
    if (s_mode != Trig::Off) {   /* else ch4 may be the USB-C receiver's */
        Dma2::stop(kCh);
        (void)UsbPd::lendDma(kCh, false);
    }
    pinAlternate(PIN_TRIG_MCU, CFG_TIM10_AF, GPIO_Mode_IN_FLOATING, GPIO_Speed_High);
    pinMode(PIN_TRIG_DIR, OUTPUT);
    digitalWrite(PIN_TRIG_DIR, HIGH);
    s_mode = Trig::Off;
}

/* ch4 from the USB-C receiver */
PA_COLD const char *trigDma()
{
    if (UsbPd::lendDma(kCh, true)) {
        return nullptr;
    }
    Debug::printf("  no trigger with I2C listening on USB-C power\r\n");
    return "not with I2C listening on USB-C power";
}

PA_COLD const char *startIn(bool rise)
{
    off();
    if (const char *no = trigDma()) {
        return no;
    }
    chan4((uint16_t)(TIM_CC4S_0 | ((uint16_t)CFG_TRIG_FILTER << 12)));
    TIM10->CCER = (uint16_t)((TIM10->CCER & ~TIM_CC4P) | (rise ? 0u : TIM_CC4P));
    TIM10->INTFR = (uint16_t)~(TIM_CC4IF | TIM_CC4OF);
    Dma2::setup(kCh, CFG_DMAREQ_TIM10_CH4, &TIM10->CH4CVR_32, false, true, 4u, DMA_Priority_Medium);
    Dma2::go(kCh, s_ts, CFG_TRIG_RING);
    s_rd             = 0u;
    s_tsWas          = s_ts[CFG_TRIG_RING - 1u];
    TIM10->DMAINTENR = (uint16_t)(TIM10->DMAINTENR | TIM_CC4DE);
    TIM10->CCER      = (uint16_t)(TIM10->CCER | TIM_CC4E);
    s_rise           = rise;
    s_mode           = Trig::In;
    return nullptr;
}

PA_COLD const char *startOut(uint32_t delayCnt, uint32_t widthCnt)
{
    off();
    if (const char *no = trigDma()) {
        return no;
    }
    const uint32_t now = TIM10->CNT_32;
    s_t0               = now + CFG_TRIG_LEAD_CNT + delayCnt;
    s_tab              = s_t0 + widthCnt;
    chan4(kOcLow);
    TIM10->CCER = (uint16_t)((TIM10->CCER & ~TIM_CC4P) | TIM_CC4E);   /* active high, output on: forced low */
    pinAlternate(PIN_TRIG_MCU, CFG_TIM10_AF, GPIO_Mode_AF_PP, GPIO_Speed_Very_High);
    digitalWrite(PIN_TRIG_DIR, LOW);   /* MCU to connector; PF7 already drives low */
    Dma2::setup(kCh, CFG_DMAREQ_TIM10_CH4, &TIM10->CH4CVR_32, true, false, 4u, DMA_Priority_High);
    Dma2::go(kCh, &s_tab, 1u);
    TIM10->CH4CVR_32 = s_t0;
    TIM10->INTFR     = (uint16_t)~TIM_CC4IF;
    TIM10->DMAINTENR = (uint16_t)(TIM10->DMAINTENR | TIM_CC4DE);
    chan4(kOcToggle);                  /* match at s_t0: high, the DMA loads s_tab; match at s_tab: low */
    s_mode = Trig::OutArmed;
    return nullptr;
}

PA_COLD bool num(const char *s, unsigned long max, unsigned long &v)
{
    char *end = nullptr;
    v         = strtoul(s, &end, 0);
    return end != s && *end == '\0' && v <= max;
}

PA_COLD uint32_t usToCnt(uint32_t us) { return us * (CFG_ACQ_TIM_HZ / 1000000u) / CFG_ACQ_PERIOD_CNT; }

/* Frames to us, = d x PERIOD_CNT / counts-per-us without the 32-bit overflow (edges 21 s apart at 200 MHz). */
PA_COLD uint32_t framesToUs(uint32_t d)
{
    constexpr uint32_t kM = CFG_ACQ_TIM_HZ / 1000000u;
    return d / kM * CFG_ACQ_PERIOD_CNT + d % kM * CFG_ACQ_PERIOD_CNT / kM;
}

PA_COLD void cmdLogic(uint8_t argc, char **argv)
{
    if (argc >= 2u && strcmp(argv[1], "on") == 0) {
        Logic::enable(true);
    } else if (argc >= 2u && strcmp(argv[1], "off") == 0) {
        Logic::enable(false);
    } else if (argc >= 2u) {
        Debug::printf("  logic [on|off]\r\n");
        return;
    }
    const uint8_t v = Logic::read();
    char          bits[9];
    for (uint8_t i = 0; i < 8u; i++) {
        bits[i] = (v & (1u << (7u - i))) ? '1' : '0';
    }
    bits[8] = '\0';
    Debug::printf("  port %s  IO7..0 %s (0x%02x)  OE_BUF %s (display)\r\n", Logic::enabled() ? "on" : "off", bits,
                  (unsigned)v, digitalRead(PIN_OE_BUF) ? "high" : "low");
    /* turned on with DIG:LIST. bus: 1 SPI, 2 I2C, 3 UART; frames sent with and without lines */
    Debug::printf("  listen %u step %u with %lu without %lu starts %lu breaks %lu\r\n", (unsigned)s_tap.bus,
                  (unsigned)(s_tap.on && s_tap.proven), (unsigned long)s_with, (unsigned long)s_without, (unsigned long)s_starts,
                  (unsigned long)s_breaks);
}

PA_COLD void status()
{
    static PA_COLD_DATA const char *const kMode[] = {"off", "in", "out armed", "pin pulse"};
    Debug::printf("  trig %s %s  DIR %s  acq %s  TIM10 %lu\r\n", kMode[(uint8_t)s_mode],
                  s_mode == Trig::In ? (s_rise ? "rise" : "fall") : "", digitalRead(PIN_TRIG_DIR) ? "in" : "out",
                  Acq::running() ? "on" : "OFF", (unsigned long)TIM10->CNT_32);
    Debug::printf("  edges %lu  lost %lu  pulses %lu\r\n", (unsigned long)s_n, (unsigned long)s_ovf,
                  (unsigned long)s_pulses);
    const uint32_t shown = s_n < 4u ? s_n : 4u;
    for (uint32_t k = 1; k <= shown; k++) {
        const uint32_t t = s_ts[(uint8_t)(s_rd - k) & (CFG_TRIG_RING - 1u)];
        if (k < shown) {
            const uint32_t p = s_ts[(uint8_t)(s_rd - k - 1u) & (CFG_TRIG_RING - 1u)];
            Debug::printf("  frame %lu  +%lu us\r\n", (unsigned long)t,
                          (unsigned long)framesToUs(t - p));
        } else {
            Debug::printf("  frame %lu\r\n", (unsigned long)t);
        }
    }
}

PA_COLD void cmdTrig(uint8_t argc, char **argv)
{
    const char *sub = argc >= 2u ? argv[1] : "status";
    if (strcmp(sub, "status") == 0) {
        status();
    } else if (strcmp(sub, "off") == 0) {
        off();
        status();
    } else if (strcmp(sub, "in") == 0) {
        if (!Acq::running()) {
            Debug::printf("  needs 'acq start' (timebase)\r\n");
            return;
        }
        (void)startIn(!(argc >= 3u && strcmp(argv[2], "fall") == 0));
    } else if (argc >= 2u && strcmp(argv[1], "edge") == 0) {   /* a capture by the timer itself: all of a pulse in but the pin */
        if (s_mode == Trig::In) {
            TIM10->SWEVGR = TIM_CC4G;
        }
        status();
    } else if (strcmp(sub, "out") == 0) {
        unsigned long dly = 0u, wid = CFG_TRIG_OUT_DEFAULT_US;
        if ((argc >= 3u && !num(argv[2], 100000ul, dly)) || (argc >= 4u && !num(argv[3], 100000ul, wid))) {
            Debug::printf("  trig out [delay us [width us]], max 100000\r\n");
            return;
        }
        if (!Acq::running()) {
            Debug::printf("  needs 'acq start' (timebase)\r\n");
            return;
        }
        uint32_t w = usToCnt((uint32_t)wid);
        if (w < CFG_TRIG_MIN_WIDTH_CNT) {
            w = CFG_TRIG_MIN_WIDTH_CNT;
        }
        if (startOut(usToCnt((uint32_t)dly), w) != nullptr) {
            return;
        }
        Debug::printf("  pulse armed: at frame %lu, %lu frames\r\n", (unsigned long)s_t0, (unsigned long)w);
    } else {
        Debug::printf("  trig [status|in [rise|fall]|out [delay us [width us]]|off]\r\n");
    }
}

}  // namespace

/* A half of the raw ring is in: 64 samples packed, every 160 us, only while listening. */
extern "C" void DMA2_Channel7_IRQHandler(void) PA_IRQ;
extern "C" void DMA2_Channel7_IRQHandler(void)
{
    const uint32_t f = DMA2->INTFR;
    DMA2->INTFCR     = f & Dma2::all(kA);
    if (!s_tap.on) {
        return;
    }
    const bool err = (f & kTe) != 0u;
    if (err || !LogicTap::land(s_tap, (f & kHt) != 0u, (f & Dma2::tcif(kA)) != 0u) ||
        (DMA2->INTFR & (kHt | Dma2::tcif(kA))) != 0u) {   /* the other half is full already: these words may be newer ones */
        s_tap.on = false;
        s_broke  = err ? kDmaErr : kMissed;
        Dma2::stop(kA);
        stopB();
    }
}

namespace Logic {

PA_COLD Ladder::Status begin()
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_TIM10, ENABLE);   /* Acq enables it too; the bit is the same */
    for (uint8_t i = 0; i < 8u; i++) {
        pinMode(kIo[i], INPUT);
    }
    s_mode = Trig::Off;
    return Ladder::OK;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    for (uint8_t i = 0; i < 8u; i++) {
        const uint8_t m = pinModeRead(kIo[i]);
        if (((DigIo::dir() | DigIo::used()) >> i & 1u) == 0u && m != INPUT && m != INPUT_PULLUP && m != INPUT_PULLDOWN) {
            Fmt::format(detail, n, "IO%u is not an input", (unsigned)i);
            return Ladder::FAIL;
        }
    }
    if ((digitalRead(PIN_OE_LL) != 0) != s_logic) {
        Fmt::format(detail, n, "OE_LL reads %u, expected %u", digitalRead(PIN_OE_LL) ? 1u : 0u, s_logic ? 1u : 0u);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "port %s, IO 0x%02x, trigger %s", s_logic ? "on" : "off", (unsigned)read(),
                s_mode == Trig::Off ? "off" : s_mode == Trig::In ? "in" : "out");
    return Ladder::OK;
}

PA_COLD static void pulseEnd(bool gone)
{
    off();
    if (gone) {
        Debug::printf("  pulse aborted: acquisition stopped\r\n");
    } else {
        s_pulses++;
        Debug::printf("  pulse done\r\n");
    }
}

/* gone: at least so many, further rounds of the ring in one pass do not show */
PA_COLD_SEC static void edgesLost(uint32_t gone)
{
    s_ovf += gone;
    Fault::raise(FAULT_TRIG, (uint16_t)s_ovf, faultRuntimeSeverity(FAULT_TRIG));
}

PA_COLD_SEC static void pinLook()   /* a pulse on D0 to D7: over, or its timebase is */
{
    if (Dma2::ch(kCh)->CNTR == 0u || !Acq::running()) {
        off();
    }
}

void task()   /* hot: every main-loop pass */
{
    if (DigIo::g_active) {
        DigIo::task();
    }
    if (s_tap.bus != Bus::Off) {
        tapTask();
    }
    if (s_armed) {
        const bool now = (s_ioPort->INDR & s_ioMask) != 0u;
        if ((EXTI->INTFR & s_line) != 0u || (now == s_want && s_last != s_want)) {
            s_armed = false;
            s_fired = true;
        }
        s_last = now;
    }
    if (s_mode == Trig::In) {
        const uint8_t wr = (uint8_t)((CFG_TRIG_RING - Dma2::ch(kCh)->CNTR) & (CFG_TRIG_RING - 1u));
        /* TIM10 runs on while the converter pauses, the samples do not: from here back only the pauses of this pass count */
        uint8_t n = (uint8_t)((wr - s_rd) & (CFG_TRIG_RING - 1u));
        if (s_ts[(s_rd - 1u) & (CFG_TRIG_RING - 1u)] != s_tsWas) {   /* a whole ring and n: the newest ring of them is there */
            if (n != 0u) {
                edgesLost(n);
            }
            s_rd = wr;
            n    = CFG_TRIG_RING;
        }
        for (; n != 0u; n--) {   /* the DMA stored them already */
            const uint32_t run = Acq::runId();
            s_atN              = run == s_atRun ? s_atN : 0u;
            s_atRun            = run;
            s_tsWas            = s_ts[s_rd];
            s_at[s_atN++ & (CFG_TRIG_KEEP - 1u)] = Acq::place() - (TIM10->CNT_32 - s_tsWas);
            s_rd = (uint8_t)((s_rd + 1u) & (CFG_TRIG_RING - 1u));
            s_n++;
        }
        if (TIM10->INTFR & TIM_CC4OF) {
            TIM10->INTFR = (uint16_t)~TIM_CC4OF;
            edgesLost(1u);
        }
    } else if (s_mode == Trig::Pin) {
        pinLook();
    } else if (s_mode == Trig::OutArmed) {
        const bool gone = !Acq::running();
        if (gone || (int32_t)(TIM10->CNT_32 - s_tab) > 2) {
            pulseEnd(gone);
        }
    }
}

PA_COLD uint8_t read()
{
    uint8_t v = 0u;
    for (uint8_t i = 0; i < 8u; i++) {
        if (pinPort(kIo[i])->INDR & pinMask(kIo[i])) {
            v = (uint8_t)(v | (1u << i));
        }
    }
    return v;
}

PA_COLD void enable(bool on)
{
    if (!on) {
        listen(Bus::Off);
        DigIo::off();
        disarm();   /* nothing comes in any more: a trigger that says Armed would wait for ever */
    }
    s_logic = on;
    pinMode(PIN_OE_LL, OUTPUT);
    digitalWrite(PIN_OE_LL, on ? HIGH : LOW);
}

bool enabled() { return s_logic; }

PA_COLD uint8_t  *buffer() { return reinterpret_cast<uint8_t *>(s_raw); }
PA_COLD uint32_t *queue() { return s_lines; }

/* The level changes at once. The one that ends it is written by the DMA when TIM10 reaches the count: 0 to 1 sample longer than asked. */
PA_COLD const char *pinPulse(volatile uint32_t *bshr, uint32_t now, uint32_t after, uint32_t us)
{
    if (s_mode != Trig::Off && s_mode != Trig::Pin) {
        return "trigger port in use";
    }
    if (!Acq::running()) {
        return "acquisition off";   /* its timer is the timebase */
    }
    off();
    if (!UsbPd::lendDma(kCh, true)) {
        return "not with I2C listening on USB-C power";
    }
    s_pinBshr = bshr;
    s_pinEnd  = after;
    chan4(0u);   /* OC4M 000: a match without a pin */
    Dma2::setup(kCh, CFG_DMAREQ_TIM10_CH4, bshr, true, false, 4u, DMA_Priority_High);
    Dma2::go(kCh, &s_pinEnd, 1u);
    s_mode = Trig::Pin;
    const Crit c;
    TIM10->CH4CVR_32 = TIM10->CNT_32 + usToCnt(us) + 1u;
    TIM10->INTFR     = (uint16_t)~TIM_CC4IF;
    TIM10->DMAINTENR = (uint16_t)(TIM10->DMAINTENR | TIM_CC4DE);
    *bshr            = now;
    return nullptr;
}

PA_COLD void pinStop(volatile uint32_t *bshr, uint32_t pin, bool high)
{
    if (s_mode == Trig::Pin && bshr == s_pinBshr && (s_pinEnd & (pin | pin << 16)) != 0u) {
        s_pinEnd = high ? pin : pin << 16;
        off();   /* writes it */
    }
}

PA_COLD Bus listening() { return s_tap.bus; }

PA_COLD void listen(Bus b)
{
    if (b == s_tap.bus) {
        return;
    }
    tapOff();
    if (s_tap.bus == Bus::I2c) {
        (void)UsbPd::lendDma(kB, false);
    }
    s_tap.bus = Bus::Off;
    s_broke   = 0u;
    if (b != Bus::Off) {   /* the same DMA channels, and listened lines are inputs */
        (void)DigIo::mode(DigIo::Bus::Off);
        (void)DigIo::dir((uint8_t)(DigIo::dir() & ~LogicTap::mask(b)));
    }
    if (b == Bus::I2c && !UsbPd::lendDma(kB, true)) {
        Debug::printf("  no I2C listening with the trigger on USB-C power\r\n");
        return;
    }
    if (b != Bus::Off) {
        tapSetup(b);
        s_starts = s_breaks = s_with = s_without = 0u;
        Fault::clear(FAULT_LOGIC);
        s_tap.bus = b;   /* tapTask() starts it */
    }
}

uint8_t stream(uint32_t run, uint32_t first, const uint32_t *&d)
{
    if (s_tap.bus == Bus::Off) {
        return 0u;
    }
    if (s_tap.on && s_tap.run == run && inStep()) {
        uint32_t to, end;
        {
            Crit c;
            to  = s_tap.to;
            end = LogicTap::sampled(s_tap, Dma2::ch(kA)->CNTR);
        }
        d = LogicTap::block(s_tap, first, CFG_USB_FRAME_SAMPLES, to, end);
        if (d != nullptr) {
            s_with++;
            return LogicTap::mask(s_tap.bus);
        }
    }
    s_without++;
    return 0u;
}

/* RTENR and FTENR are shared with interrupts of other modules; INTENR stays off for this line. */
PA_COLD static void edges(uint32_t rise, uint32_t fall)
{
    const uint32_t m = Hal::irqDisable();
    EXTI->RTENR = (EXTI->RTENR & ~s_line) | rise;
    EXTI->FTENR = (EXTI->FTENR & ~s_line) | fall;
    Hal::irqRestore(m);
}

PA_COLD void disarm()
{
    s_armed = s_fired = false;
    if (s_line != 0u) {
        edges(0u, 0u);
        EXTI->INTFR = s_line;   /* write 1 clears; other lines keep theirs */
        s_line      = 0u;
    }
}

PA_COLD void arm(uint8_t io, bool rise)
{
    disarm();
    const uint8_t pin = kIo[io & 7u], bit = (uint8_t)(pin & 15u);
    s_ioPort = pinPort(pin);
    s_ioMask = pinMask(pin);
    s_want   = rise;
    if (bit != CFG_TRIP_EXTI_BIT) {
        static_assert((PIN_IO1_SCK & 15u) != (PIN_RDY_AD & 15u) && (PIN_IO5_SCL & 15u) != (PIN_RDY_AD & 15u), "IO on a used line");
        s_line = 1u << bit;
        GPIO_EXTILineConfig((uint8_t)(pin >> 4), bit);
        edges(rise ? s_line : 0u, rise ? 0u : s_line);
        EXTI->INTFR = s_line;
    }
    s_last  = (s_ioPort->INDR & s_ioMask) != 0u;
    s_armed = true;
}

bool armed() { return s_armed; }

bool fired()
{
    if (!s_fired) {
        return false;
    }
    disarm();
    return true;
}

PA_COLD const char *trigIn(bool rise)
{
    if (!Acq::running()) {
        return "acquisition off";   /* its timer is the timebase */
    }
    return startIn(rise);
}

PA_COLD const char *trigOut(uint32_t delayUs, uint32_t widthUs)
{
    if (!Acq::running()) {
        return "acquisition off";
    }
    const uint32_t w = usToCnt(widthUs);
    return startOut(usToCnt(delayUs), w < CFG_TRIG_MIN_WIDTH_CNT ? CFG_TRIG_MIN_WIDTH_CNT : w);
}

PA_COLD void    trigOff() { off(); }
uint32_t        pulses() { return s_n; }
PA_COLD uint8_t pulsesKept() { return (uint8_t)(s_atN < CFG_TRIG_KEEP ? s_atN : CFG_TRIG_KEEP); }
PA_COLD uint32_t pulseAt(uint8_t i) { return s_at[(s_atN - 1u - i) & (CFG_TRIG_KEEP - 1u)]; }
PA_COLD uint32_t pulseRun() { return s_atRun; }
PA_COLD uint8_t trigMode() { return s_mode == Trig::Pin ? (uint8_t)Trig::Off : (uint8_t)s_mode; }

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"logic", "logic [on|off]: 8-channel port", cmdLogic},
    {"trig", "trig [in|out|off|edge|status]: trigger port", cmdTrig},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Logic
