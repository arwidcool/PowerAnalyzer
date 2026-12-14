#include "board/Logic.h"

#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "pa_cold.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Dma2_h417.h"
#include "system/Fault.h"
#include "system/Fmt.h"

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

enum class Trig : uint8_t { Off, In, OutArmed };

uint32_t s_ts[CFG_TRIG_RING];   /* DMA ring: TIM10 CH4 capture */
uint32_t s_tab;                 /* end of the pulse: the DMA writes it into the compare register */
uint32_t s_t0;
uint8_t  s_rd;
uint32_t s_n, s_ovf, s_pulses;
Trig     s_mode;
bool     s_rise = true;
bool     s_logic;

constexpr uint16_t kOcLow    = (uint16_t)(4u << 12);   /* OC4M 100: forced inactive */
constexpr uint16_t kOcToggle = (uint16_t)(3u << 12);   /* OC4M 011 */

PA_COLD void chan4(uint16_t hi)   /* CHCTLR2 high byte is channel 4, the low byte is channel 3 (Acq uses TIM9, not TIM10) */
{
    TIM10->CHCTLR2 = (uint16_t)((TIM10->CHCTLR2 & 0x00FFu) | hi);
}

/* Capture and compare off, DMA stopped, PF7 an input, the connector side drives the line. */
PA_COLD void off()
{
    TIM10->DMAINTENR = (uint16_t)(TIM10->DMAINTENR & ~TIM_CC4DE);
    TIM10->CCER      = (uint16_t)(TIM10->CCER & ~TIM_CC4E);
    Dma2::stop(kCh);
    pinAlternate(PIN_TRIG_MCU, CFG_TIM10_AF, GPIO_Mode_IN_FLOATING, GPIO_Speed_High);
    pinMode(PIN_TRIG_DIR, OUTPUT);
    digitalWrite(PIN_TRIG_DIR, HIGH);
    s_mode = Trig::Off;
}

PA_COLD void startIn(bool rise)
{
    off();
    chan4((uint16_t)(TIM_CC4S_0 | ((uint16_t)CFG_TRIG_FILTER << 12)));
    TIM10->CCER = (uint16_t)((TIM10->CCER & ~TIM_CC4P) | (rise ? 0u : TIM_CC4P));
    TIM10->INTFR = (uint16_t)~(TIM_CC4IF | TIM_CC4OF);
    Dma2::setup(kCh, CFG_DMAREQ_TIM10_CH4, &TIM10->CH4CVR_32, false, true, 4u, DMA_Priority_Medium);
    Dma2::go(kCh, s_ts, CFG_TRIG_RING);
    s_rd             = 0u;
    TIM10->DMAINTENR = (uint16_t)(TIM10->DMAINTENR | TIM_CC4DE);
    TIM10->CCER      = (uint16_t)(TIM10->CCER | TIM_CC4E);
    s_rise           = rise;
    s_mode           = Trig::In;
}

PA_COLD void startOut(uint32_t delayCnt, uint32_t widthCnt)
{
    off();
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
}

PA_COLD void status()
{
    static const char *const kMode[] = {"off", "in", "out armed"};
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
        startIn(!(argc >= 3u && strcmp(argv[2], "fall") == 0));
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
        startOut(usToCnt((uint32_t)dly), w);
        Debug::printf("  pulse armed: at frame %lu, %lu frames\r\n", (unsigned long)s_t0, (unsigned long)w);
    } else {
        Debug::printf("  trig [status|in [rise|fall]|out [delay us [width us]]|off]\r\n");
    }
}

}  // namespace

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
        if (m != INPUT && m != INPUT_PULLUP && m != INPUT_PULLDOWN) {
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

void task()   /* hot: every main-loop pass */
{
    if (s_mode == Trig::In) {
        const uint8_t wr = (uint8_t)((CFG_TRIG_RING - Dma2::ch(kCh)->CNTR) & (CFG_TRIG_RING - 1u));
        s_n += (uint8_t)((wr - s_rd) & (CFG_TRIG_RING - 1u));   /* the DMA stored them already */
        s_rd = wr;
        if (TIM10->INTFR & TIM_CC4OF) {
            TIM10->INTFR = (uint16_t)~TIM_CC4OF;
            s_ovf++;
            Fault::raise(FAULT_TRIG, (uint16_t)s_ovf, faultRuntimeSeverity(FAULT_TRIG));
        }
    } else if (s_mode == Trig::OutArmed) {
        const bool gone = !Acq::running();
        if (gone || (int32_t)(TIM10->CNT_32 - s_tab) > 2) {
            off();
            if (gone) {
                Debug::printf("  pulse aborted: acquisition stopped\r\n");
            } else {
                s_pulses++;
                Debug::printf("  pulse done\r\n");
            }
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
    s_logic = on;
    pinMode(PIN_OE_LL, OUTPUT);
    digitalWrite(PIN_OE_LL, on ? HIGH : LOW);
}

PA_COLD bool enabled() { return s_logic; }

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"logic", "logic [on|off]: 8-channel port", cmdLogic},
    {"trig", "trig [in|out|off|status]: trigger port", cmdTrig},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Logic
