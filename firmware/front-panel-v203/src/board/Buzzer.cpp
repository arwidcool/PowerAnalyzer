#include "board/Buzzer.h"

#include <stddef.h>
#include <stdlib.h>

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_irq.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Dma_v203.h"
#include "system/Fmt.h"
#include "system/Hal.h"

#include "board/Clock.h"

static_assert(PIN_BUZZER_PWM == PA2, "TIM2 CH3 = PA2 (no remap)");
static_assert(CFG_DMA_BUZ_CH == 7u, "TIM2_CH4 is DMA ch7 (RM Table 11-5)");
/* The burst writes ATRLR, RPTCR, CH1CVR, CH2CVR, CH3CVR (DBA 11, 5 transfers). CH1/CH2 have no output on TIM2. */
static_assert(offsetof(TIM_TypeDef, ATRLR) == 0x2Cu && offsetof(TIM_TypeDef, CH3CVR) == 0x3Cu, "TIM2 register layout");

namespace {

constexpr uint8_t  kDba      = 0x2Cu / 4u;   /* ATRLR */
constexpr uint8_t  kWords    = 5u;           /* ATRLR .. CH3CVR */
constexpr uint8_t  kIdxArr   = 0u;
constexpr uint8_t  kIdxDuty  = 4u;
constexpr uint16_t kHalf     = CFG_BUZ_HALF_PERIODS;
constexpr uint16_t kBufWords = 2u * kHalf * kWords;
constexpr uint16_t kOc3Pwm1  = 0x0060u;      /* OC3M = 110, CHCTLR2 bits 4-6 */
constexpr uint32_t kHtie     = 1u << 2;
constexpr uint32_t kP16      = 1u << 8, kM16 = 1u << 10;
constexpr uint16_t kIdleArr  = 2499u;        /* 200 us at 12.5 MHz: the silent lead-in period */

volatile uint16_t s_buf[kBufWords];

/* Score state, only touched by the DMA interrupt while playing. */
const Buzzer::Note *s_notes;
uint8_t             s_count;
uint8_t             s_idx;
uint32_t            s_t;         /* timer counts into the current note */
uint32_t            s_fromHz;    /* glide start */
uint32_t            s_lastHz;    /* last frequency sent */
uint8_t             s_silentFills;
volatile bool       s_playing;
volatile uint32_t   s_periods, s_fills;
uint32_t            s_timHz;     /* TIM2 count rate */
uint8_t             s_volume = CFG_BUZ_VOLUME;
Buzzer::Note        s_tone;

/* play, tone and stop only leave a request and pend the buzzer's own interrupt. Everything above is touched there
 * alone, so a SOUND frame and a console command cannot meet in the middle of a start, and the link interrupt does not
 * wait for the first two refills. */
enum class Req : uint8_t { None, Play, Tone, Stop };
volatile Req        s_req;
const Buzzer::Note *s_reqNotes;
uint8_t             s_reqCount;
Buzzer::Note        s_reqTone;
volatile uint32_t   s_fillUsMax;   /* longest interrupt with a refill or a start */

/* duty (Q16 of the period) that gives a fundamental of amplitude k/16: asin(k/16) / pi. 50 % is the loudest. */
const uint16_t kDutyLut[17] = {0,     1305,  2614,  3935,  5271,  6630,  8019,  9447, 10923,
                               12461, 14084, 15817, 17691, 19775, 22226, 25309, 32768};

/* 2^(n/12) in Q16, n = 0..24: chord intervals */
const uint32_t kSemi[25] = {65536,  69433,  73562,  77936,  82570,  87480,  92682,  98193,  104032,
                            110218, 116772, 123715, 131072, 138866, 147123, 155872, 165140, 174960,
                            185364, 196386, 208064, 220436, 233544, 247431, 262144};
/* sin over a quarter turn, 17 points, Q7 */
const uint8_t kSinQ[17] = {0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126, 127};

int32_t sinQ7(uint32_t ph)   /* phase 0-255 = one turn, -127..127 */
{
    const uint32_t q = ph & 63u, i = (ph & 64u) ? 64u - q : q;   /* 0..64 within the quarter */
    const int32_t  v = (int32_t)kSinQ[i >> 2] + (int32_t)((kSinQ[(i >> 2) + (i < 64u ? 1u : 0u)] - kSinQ[i >> 2]) * (int32_t)(i & 3u) >> 2);
    return (ph & 128u) ? -v : v;
}

uint32_t ticks(uint32_t ms) { return ms * (s_timHz / 1000u); }

/* min(t, d) / d in Q12; both halved until d fits so the product stays in 32 bits. */
uint32_t ratio(uint32_t t, uint32_t d)
{
    if (d == 0u || t >= d) {
        return 4096u;
    }
    while (d >= (1u << 20)) {
        t >>= 1;
        d >>= 1;
    }
    return (t << 12) / d;
}

uint32_t easeOut(uint32_t x)   /* 1 - (1 - x)^3, Q12 */
{
    const uint32_t y = 4096u - x;
    return 4096u - ((((y * y) >> 12) * y) >> 12);
}

/* Envelope 0-255 at time t into note n. */
uint32_t envelope(const Buzzer::Note &n, uint32_t t)
{
    const uint32_t dur = ticks(n.ms);
    const uint32_t att = ticks(n.attackMs);
    const uint32_t rel = ticks(n.releaseMs) < dur ? ticks(n.releaseMs) : dur;
    const uint32_t relStart = dur - rel;
    const uint32_t holdEnd  = (uint32_t)n.peak * n.hold / 255u;
    if (t < att && t < relStart) {
        return (uint32_t)n.peak * ratio(t, att) >> 12;
    }
    if (t < relStart) {
        const uint32_t x = ratio(t - att, relStart > att ? relStart - att : 1u);
        return n.peak - (((uint32_t)n.peak - holdEnd) * x >> 12);
    }
    const uint32_t start = relStart > att ? holdEnd : n.peak;
    return start * (4096u - ratio(t - relStart, rel)) >> 12;
}

uint16_t dutyFor(uint32_t arr, uint32_t env)
{
    uint32_t a = env * env / 255u;                 /* squared: fades sound even to the ear */
    a          = a * s_volume / 255u;              /* 0-255 */
    const uint32_t k = a >> 4, f = a & 15u;        /* LUT index and 1/16 step */
    const uint32_t q = kDutyLut[k] + (k < 16u ? ((uint32_t)(kDutyLut[k + 1u] - kDutyLut[k]) * f >> 4) : 0u);
    return (uint16_t)(((arr + 1u) * q) >> 16);
}

/* One period: pitch and duty for the score position, then advance the time by that period. */
void nextPeriod(volatile uint16_t *w)
{
    while (s_idx < s_count && s_t >= ticks(s_notes[s_idx].ms)) {
        s_t -= ticks(s_notes[s_idx].ms);
        s_fromHz = s_lastHz;
        s_idx++;
    }
    uint32_t arr = kIdleArr, duty = 0u;
    if (s_idx < s_count && s_notes[s_idx].hz != 0u) {
        const Buzzer::Note &n = s_notes[s_idx];
        const uint32_t tms  = s_t / (s_timHz / 1000u);
        const uint32_t from = s_fromHz != 0u ? s_fromHz : n.fromHz;
        uint32_t       hz   = n.hz;
        if (n.chordMs != 0u) {   /* chord cycling: root, +semi1, +semi2 in turn */
            const uint8_t voices = n.semi2 != 0u ? 3u : n.semi1 != 0u ? 2u : 1u;
            const uint8_t v      = (uint8_t)((tms / n.chordMs) % voices);
            const uint8_t semi   = v == 1u ? n.semi1 : v == 2u ? n.semi2 : 0u;
            hz                   = hz * kSemi[semi < 25u ? semi : 24u] >> 16;   /* 8000 x 262144 fits 32 bits */
        }
        if (from != 0u && n.glideMs != 0u) {
            const int32_t e = (int32_t)easeOut(ratio(s_t, ticks(n.glideMs)));
            hz = (uint32_t)((int32_t)from + (((int32_t)hz - (int32_t)from) * e >> 12));
        }
        if (n.vibCents != 0u && tms > n.vibDelayMs) {   /* vibrato, faded in over CFG_BUZ_VIB_RAMP_MS */
            const uint32_t ph   = (tms - n.vibDelayMs) * n.vibRateX10 * 256u / 10000u;
            const uint32_t ramp = ratio(tms - n.vibDelayMs, CFG_BUZ_VIB_RAMP_MS);           /* Q12 */
            const int32_t  c    = (int32_t)n.vibCents * sinQ7(ph) * (int32_t)ramp >> 12;    /* cents x 127 */
            hz = (uint32_t)((int32_t)hz + (int32_t)hz * c / (127 * 1731));                  /* 1 cent = 1/1731 */
        }
        hz       = hz < CFG_BUZ_MIN_HZ ? CFG_BUZ_MIN_HZ : hz > CFG_BUZ_MAX_HZ ? CFG_BUZ_MAX_HZ : hz;
        arr      = s_timHz / hz - 1u;
        duty     = dutyFor(arr, envelope(n, s_t));
        if (n.width0 != 0u || n.width1 != 0u) {   /* pulse width sweep: timbre, and level with it */
            const uint32_t w0 = n.width0 ? n.width0 : 255u, w1 = n.width1 ? n.width1 : w0;
            const uint32_t w  = w0 + (((int32_t)w1 - (int32_t)w0) * (int32_t)ratio(s_t, ticks(n.ms)) >> 12);
            duty              = duty * w / 255u;
        }
        s_lastHz = hz;
    } else if (s_idx < s_count) {
        s_lastHz = 0u;   /* rest: the next note starts clean */
    }
    w[kIdxArr]  = (uint16_t)arr;
    w[1]        = 0u;
    w[2]        = 0u;
    w[3]        = 0u;
    w[kIdxDuty] = (uint16_t)duty;
    s_t += arr + 1u;
    s_periods++;
}

void fill(uint8_t half)
{
    s_fills++;
    const bool done = s_idx >= s_count;
    volatile uint16_t *w = &s_buf[half * kHalf * kWords];
    for (uint16_t i = 0u; i < kHalf; i++, w += kWords) {
        nextPeriod(w);
    }
    s_silentFills = done ? (uint8_t)(s_silentFills + 1u) : 0u;
}

void halt()
{
    TIM2->DMAINTENR = 0u;
    Dma::stop(CFG_DMA_BUZ_CH);
    TIM2->CTLR1  = 0u;
    TIM2->CH3CVR = 0u;       /* PWM1 with compare 0: CH3 low, FET off */
    TIM2->SWEVGR = TIM_UG;   /* CH3CVR is preloaded: without this the old duty stays in force and CH3 can stay high */
    TIM2->INTFR  = 0u;
    s_playing    = false;
}

void start(const Buzzer::Note *notes, uint8_t count)   /* after halt(), in the buzzer interrupt */
{
    s_notes       = notes;
    s_count       = count;
    s_idx         = 0u;
    s_t           = 0u;
    s_fromHz      = 0u;
    s_lastHz      = 0u;
    s_silentFills = 0u;
    fill(0u);
    fill(1u);
    TIM2->ATRLR  = kIdleArr;   /* one silent period, then the first buffered one */
    TIM2->SWEVGR = TIM_UG;
    TIM2->INTFR  = 0u;
    DMA_Channel_TypeDef *c = Dma::ch(CFG_DMA_BUZ_CH);
    DMA1->INTFCR = Dma::all(CFG_DMA_BUZ_CH);
    c->MADDR     = (uint32_t)(uintptr_t)s_buf;
    c->CNTR      = kBufWords;
    c->CFGR |= Dma::kEn;
    s_playing       = true;
    TIM2->DMAINTENR = TIM_CC4DE;
    TIM2->CTLR1     = TIM_ARPE | TIM_CEN;
}

void request(Req r, const Buzzer::Note *notes, uint8_t count, const Buzzer::Note *tone)
{
    const uint32_t g = Hal::irqDisable();
    s_reqNotes       = notes;
    s_reqCount       = count;
    if (tone) {
        s_reqTone = *tone;
    }
    s_req = r;
    NVIC_SetPendingIRQ(DMA1_Channel7_IRQn);
    Hal::irqRestore(g);
}

void serve(uint32_t f)
{
    const Req r = s_req;
    if (r != Req::None) {
        s_req = Req::None;
        halt();
        if (r == Req::Play) {
            start(s_reqNotes, s_reqCount);
        } else if (r == Req::Tone) {
            s_tone = s_reqTone;
            start(&s_tone, 1u);
        }
        return;
    }
    const uint8_t sh = (uint8_t)((CFG_DMA_BUZ_CH - 1u) * 4u);
    if ((f & (6u << sh)) == 0u || !s_playing) {
        return;
    }
    if (s_silentFills >= 2u) {
        halt();
        return;
    }
    if (f & (4u << sh)) {        /* HTIF: first half done */
        fill(0u);
    }
    if (f & (2u << sh)) {        /* TCIF: second half done */
        fill(1u);
    }
}

}  // namespace

/* Half of the buffer has gone to the timer: compute its next contents. Score over and both halves silent: stop. A
 * request from play, tone or stop pends this interrupt too. */
extern "C" void DMA1_Channel7_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel7_IRQHandler(void)
{
    NVIC_ClearPendingIRQ(DMA1_Channel7_IRQn);   /* before the flags and s_req are read: anything later pends it again */
    const uint32_t f  = DMA1->INTFR;
    DMA1->INTFCR      = Dma::all(CFG_DMA_BUZ_CH);
    const uint32_t t0 = micros();
    serve(f);
    const uint32_t us = micros() - t0;
    if (us > s_fillUsMax) {
        s_fillUsMax = us;
    }
}

PA_COLD Ladder::Status Buzzer::begin()
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);
    s_timHz          = Clock::hclkHz() / (CFG_BUZ_PSC + 1u);   /* TIM2 counts at HCLK: 2 x PCLK1, or PCLK1 undivided */
    TIM2->CTLR1      = 0u;
    TIM2->DMAINTENR  = 0u;
    TIM2->CHCTLR2    = kOc3Pwm1 | TIM_OC3PE;   /* CH3 PWM, preloaded; CH4 frozen compare (DMA trigger only) */
    TIM2->CCER       = TIM_CC3E;
    TIM2->PSC        = CFG_BUZ_PSC;
    TIM2->ATRLR      = kIdleArr;
    TIM2->CH3CVR     = 0u;
    TIM2->CH4CVR     = 1u;
    TIM2->SWEVGR     = TIM_UG;                 /* loads PSC */
    TIM2->INTFR      = 0u;
    TIM2->DMACFGR    = (uint16_t)(((kWords - 1u) << 8) | kDba);
    pinAlternate(PIN_BUZZER_PWM, true);        /* timer drives it now: low while stopped (compare 0) */

    DMA_Channel_TypeDef *c = Dma::ch(CFG_DMA_BUZ_CH);
    c->CFGR  = 0u;
    c->PADDR = (uint32_t)(uintptr_t)&TIM2->DMAADR;
    c->MADDR = (uint32_t)(uintptr_t)s_buf;
    c->CNTR  = kBufWords;
    c->CFGR  = Dma::kMinc | Dma::kDir | Dma::kCirc | Dma::kPlLow | kP16 | kM16 | kHtie | Dma::kTcie;
    NVIC_EnableIRQ(DMA1_Channel7_IRQn);
    return Ladder::OK;
}

/* Reads the timer back: CH3 PWM with preload, output on, burst aimed at ATRLR..CH3CVR, idle and low. */
PA_COLD Ladder::Status Buzzer::verify(char *detail, size_t n)
{
    const bool ok = (TIM2->CHCTLR2 & (TIM_OC3M | TIM_OC3PE)) == (kOc3Pwm1 | TIM_OC3PE) && (TIM2->CCER & TIM_CC3E) &&
                    TIM2->PSC == CFG_BUZ_PSC && TIM2->DMACFGR == (uint16_t)(((kWords - 1u) << 8) | kDba) &&
                    (Buzzer::playing() || TIM2->CH3CVR == 0u);
    if (!ok) {
        Fmt::format(detail, n, "TIM2 CHCTLR2 0x%04x CCER 0x%04x PSC %u DMACFGR 0x%04x", (unsigned)TIM2->CHCTLR2,
                    (unsigned)TIM2->CCER, (unsigned)TIM2->PSC, (unsigned)TIM2->DMACFGR);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "TIM2 CH3 PWM, DMA ch%u burst, %lu Hz count", (unsigned)CFG_DMA_BUZ_CH,
                (unsigned long)s_timHz);
    return Ladder::OK;
}

PA_COLD void Buzzer::stop() { request(Req::Stop, nullptr, 0u, nullptr); }

PA_COLD void Buzzer::play(const Note *notes, uint8_t count) { request(Req::Play, notes, count, nullptr); }

PA_COLD void Buzzer::tone(uint16_t hz, uint16_t ms)
{
    const Note n{hz, ms, 0u, 5u, (uint16_t)(ms > 60u ? 30u : ms / 2u), 255u, 255u};
    request(Req::Tone, nullptr, 0u, &n);
}

bool Buzzer::playing() { return s_playing || s_req != Req::None; }

void Buzzer::retune()
{
    s_timHz = Clock::hclkHz() / (CFG_BUZ_PSC + 1u);
    stop();   /* the note times of a running score are in counts of the old clock */
}

void Buzzer::volume(uint8_t v) { s_volume = v; }

/* ---- jingle candidates, timed to the boot animation (marketing/boot-animation/REPORT.md):
 *      letters slide in 0.06-1.6 s, light sweep 1.15-2.45 s, accent line 2.05-3.35 s. E major, the loud notes
 *      near the 2.7 kHz resonance (E7 2637 Hz). ---- */
namespace {

/* hz,   ms, glide, attack, release, peak, hold */
const Buzzer::Note kJ1[] = {   /* 1 Arpeggio: E6 G#6 B6 rising with the letters, E7 rings out as they settle */
    {0,      60,   0,  0,   0,   0,   0},
    {1319,  130,  25, 12,   0, 150, 220},
    {1661,  130,  25, 10,   0, 175, 220},
    {1976,  130,  25, 10,   0, 200, 220},
    {2637, 1200,  30, 10, 900, 255, 180},
};
const Buzzer::Note kJ2[] = {   /* 2 Chime: B6 then E7, a rising fourth, long ring */
    {0,      60,   0,  0,   0,   0,   0},
    {1976,  180,   0, 10,  40, 230, 200},
    {2637, 1300,  20,  8, 1000, 255, 170},
};
const Buzzer::Note kJ3[] = {   /* 3 Glide: one voice eases up B6 -> E7 like the letters, a soft B7 sparkle with the sweep, lands on E7 with the line */
    {0,      60,   0,  0,   0,   0,   0},
    {1976,   80,   0, 70,   0, 200, 255},
    {2637, 1010, 900,  0,   0, 220, 255},
    {3951,  450,  60,  20, 250, 140, 160},
    {0,     450,   0,  0,   0,   0,   0},
    {2637, 1300,   0,  10, 1000, 230, 170},
};
const Buzzer::Note kJ4[] = {   /* 4 Full timeline: arpeggio, sweep glide E7 -> B7 and back, landing E7 with the accent line */
    {0,      60,   0,  0,   0,   0,   0},
    {1319,  130,  25, 12,   0, 150, 220},
    {1661,  130,  25, 10,   0, 175, 220},
    {1976,  130,  25, 10,   0, 200, 220},
    {2637,  700,  30, 10,   0, 255, 150},
    {3322,  450, 300,  0,   0, 150, 120},
    {2637,  450, 350,  0, 200, 130,  90},
    {2637, 1300,   0, 10, 1050, 230, 170},
};
const Buzzer::Note kJ5[] = {   /* 5 Arpeggio, slower: each note glides most of its length into the next */
    {0,      60,   0,  0,    0,   0,   0},
    {988,    60,   0, 40,    0, 120, 255},
    {1319,  240, 180, 30,    0, 160, 230},
    {1661,  240, 180,  0,    0, 185, 230},
    {1976,  240, 180,  0,    0, 210, 230},
    {2637, 1600, 220,  0, 1200, 255, 170},
};
const Buzzer::Note kJ6[] = {   /* 6 Arpeggio, slowest: longer glides, longer ring */
    {0,      60,   0,  0,    0,   0,   0},
    {988,    80,   0, 60,    0, 120, 255},
    {1319,  320, 260, 30,    0, 160, 230},
    {1661,  320, 260,  0,    0, 185, 230},
    {1976,  320, 260,  0,    0, 210, 230},
    {2637, 1900, 300,  0, 1400, 255, 170},
};
/* ---- F# minor set (owner 12-21: "the best possible, creative, F# minor"), research/D-buzzer-sound.md techniques.
 * Tonic F#7 2960 Hz sits just above the 2.7 kHz resonance, so it rings loudest. Notes near the resonance get a lower
 * peak, notes far from it the full 255, so the line sounds even. Hz: C#6 1109, F#6 1480, A6 1760, B6 1976, C#7 2217,
 * D7 2349, E#7 2794, F#7 2960, A7 3520, F#5 740.
 * Fields: hz, ms, glide, att, rel, peak, hold, fromHz, vibCents, vibRateX10, vibDelay, chordMs, semi1, semi2, w0, w1 */
const Buzzer::Note kJ7[] = {   /* 7 Nocturne: scoop from silence into the minor arpeggio, F#7 sings (late vibrato) and thins as it dies, one echo */
    {0,      40,   0, 0,   0,   0,   0},
    {1480,  180,  90, 8,   0, 240, 230, 1109},
    {1760,  170,  25, 0,   0, 245, 230},
    {2217,  170,  25, 0,   0, 215, 230},
    {2960, 1100,  30, 0, 800, 220, 170, 0, 14, 55, 350, 0, 0, 0, 255, 90},
    {0,      80,   0, 0,   0,   0,   0},
    {2960,  260,   0, 4, 200, 120, 255, 0,  0,  0,   0, 0, 0, 0, 140, 60},
};
const Buzzer::Note kJ8[] = {   /* 8 Minor bloom: A6, C#7, then an F#m chord struck (C#7 F#7 A7 cycled 14 ms) that resolves to F#7 alone */
    {0,      40,   0, 0,   0,   0,   0},
    {1760,  110,   0, 5,  30, 230, 255},
    {2217,  110,   0, 4,  30, 200, 255},
    {2217,  650,   0, 2,   0, 230, 140, 0,  0,  0,   0, 14, 5, 8},
    {2960, 1000,  40, 0, 800, 200, 170, 0, 12, 55, 200},
};
const Buzzer::Note kJ9[] = {   /* 9 Leading tone: two thin ticks, then A6 C#7 E#7 (harmonic minor) up to F#7, which opens from thin to full */
    {0,      40,   0, 0,   0,   0,   0},
    {2217,   50,   0, 3,  20, 230, 255, 0,  0,  0,   0, 0, 0, 0, 96, 96},
    {0,      90,   0, 0,   0,   0,   0},
    {2217,   50,   0, 3,  20, 230, 255, 0,  0,  0,   0, 0, 0, 0, 96, 96},
    {0,      90,   0, 0,   0,   0,   0},
    {1760,  140,   0, 5,  20, 245, 240},
    {2217,  140,  20, 0,  20, 215, 240},
    {2794,  160,  20, 0,  20, 205, 240},
    {2960, 1100,  25, 0, 800, 215, 170, 0, 10, 60, 400, 0, 0, 0, 90, 255},
};
const Buzzer::Note kJ10[] = {  /* 10 Sweep and shimmer: F#5 swoosh up two octaves while the tone opens, an F#m shimmer, F#7 with two echoes */
    {0,      30,   0,  0,   0,   0,   0},
    {2960,  550, 550, 40,   0, 210, 255, 740, 0, 0, 0, 0, 0, 0, 60, 255},
    {2217,  500,   0,  3,   0, 200, 150, 0,  0, 0, 0, 16, 5, 8, 255, 140},
    {2960,  220,  30,  0, 150, 190, 255},
    {0,      70,   0,  0,   0,   0,   0},
    {2960,  180,   0,  3, 140, 130, 255, 0,  0, 0, 0, 0, 0, 0, 120, 120},
    {0,      70,   0,  0,   0,   0,   0},
    {2960,  260,   0,  3, 230,  80, 255, 0,  0, 0, 0, 0, 0, 0, 90, 90},
};
const Buzzer::Note kJ11[] = {  /* 11 Theme: a short F# minor tune, C#7 B6 A6 B6 C#7, the D7 colour, up to F#7, a faint F#m chord tail */
    {0,      40,   0, 0,   0,   0,   0},
    {2217,  150,   0, 4,  15, 210, 240},
    {1976,  150,  30, 0,  15, 230, 240},
    {1760,  150,  30, 0,  15, 245, 240},
    {1976,  150,  30, 0,  15, 230, 240},
    {2217,  300,  30, 0,  40, 210, 220, 0,  8, 60, 150},
    {2349,  120,   0, 3,  15, 205, 240},
    {2217,  120,  25, 0,  15, 210, 240},
    {2960,  900,  60, 0, 700, 215, 170, 0, 12, 55, 300, 0, 0, 0, 255, 110},
    {2960,  350,   0, 3, 330, 110, 200, 0,  0,  0,   0, 14, 3, 7},
};
/* ---- Boot set (owner 12-21: fits the intro animation and the product; then "lower pitch, not so annoying", then
 * "a bit lower overall"). Timed to marketing/boot-animation/REPORT.md, t = 0 at its first frame: letters 0.06-0.56
 * (42 ms stagger, "Analyzer" from 0.27), light sweep 1.15-2.45, accent line 2.05-3.35, tagline SOURCE . MEASURE .
 * STREAM 2.75-3.75, fade 4.2. Every sound ends at 4.20 s, before the fade. F# minor, tonic F#5 740 Hz, body 415-1110 Hz,
 * soft attacks, full (50 %) pulse width so there are no even overtones; A5 880 Hz at 1/3 duty (width 170) so its 3rd
 * overtone (2640 Hz) does not ring on the 2.7 kHz resonance. Hz: F#4 370, G#4 415, A4 440, B4 494, C#5 554, D5 587,
 * E5 659, E#5 698, F#5 740, G#5 831, A5 880, B5 988, C#6 1109. ---- */
const Buzzer::Note kJ12[] = {  /* 12 Signal: a soft note per letter (harmonic minor run G#4 to C#6), the sweep as an F#m chord
                                 *    that swells and fades, the line as a glide up, the tagline as C#5 E5 F#5 */
    {0,      60,   0, 0,   0,   0,   0},
    {415  , 28,   0, 4,  16, 210, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {440  , 28,   0, 4,  16, 210, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {494  , 28,   0, 4,  16, 210, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {554  , 28,   0, 4,  16, 210, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {587  , 28,   0, 4,  16, 210, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {698  , 28,   0, 4,  16, 230, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {740  , 28,   0, 4,  16, 230, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {831  , 28,   0, 4,  16, 230, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {880  , 28,   0, 4,  16, 230, 255, 0,  0,  0,   0, 0, 0, 0, 170, 170},
    {0,      14,   0, 0,   0,   0,   0},
    {988  , 28,   0, 4,  16, 230, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {1109 , 28,   0, 4,  16, 230, 255, 0,  0,  0,   0, 0, 0, 0, 255, 255},
    {0,      14,   0, 0,   0,   0,   0},
    {1109,  628,   0, 4, 600, 235, 140},
    {740,   450,   0, 440,  0, 180, 255, 0,  0,  0,   0, 18, 3, 7},
    {740,   450,   0, 0, 440, 180, 255, 0,  0,  0,   0, 18, 3, 7},
    {0,      10,   0, 0,   0,   0,   0},
    {554,   690, 680, 30,  0, 220, 255, 415},
    {554,   230,   0, 6,  50, 240, 230},
    {659,   230,  20, 6,  50, 240, 230},
    {740,   990,  25, 6, 820, 245, 170, 0, 10, 50, 300},
};
const Buzzer::Note kJ13[] = {  /* 13 Glint: quiet until the orange "Analyzer", a low scoop under it, one soft A5 on the sweep,
                                 *    the line rises into an F#m chord as it lands, F#5 rings */
    {0,     270,   0, 0,   0,   0,   0},
    {554,   880, 500, 80, 450, 220, 200, 415},
    {0,     400,   0, 0,   0,   0,   0},
    {880,   500,   0, 10, 470, 170, 255, 0,  8, 60,   0, 0, 0, 0, 170, 170},
    {0,      10,   0, 0,   0,   0,   0},
    {740,   690, 680, 30,  0, 230, 255, 415},
    {554,   600,   0, 6,   0, 240, 150, 0,  0,  0,   0, 18, 5, 8},
    {740,   850,  40, 0, 720, 245, 170, 0, 10, 50, 150},
};
const Buzzer::Note kJ14[] = {  /* 14 Source Measure Stream: C#5 and F#5 as "Power" and "Analyzer" appear, a soft chord swell on
                                 *    the sweep, the line glides in, the tagline as C#5, E#5, then the chord turns major (F#) */
    {0,      60,   0, 0,   0,   0,   0},
    {554,   210,   0, 12, 80, 235, 230},
    {740,   300,  25, 6, 220, 230, 200},
    {0,     580,   0, 0,   0,   0,   0},
    {554,   450,   0, 440,  0, 170, 255, 0,  0,  0,   0, 18, 5, 8},
    {554,   450,   0, 0, 440, 170, 255, 0,  0,  0,   0, 18, 5, 8},
    {0,      10,   0, 0,   0,   0,   0},
    {554,   690, 680, 30,  0, 220, 255, 415},
    {554,   230,   0, 6,  50, 240, 230},
    {698,   230,  20, 6,  50, 240, 230},
    {554,   400,   0, 4,   0, 240, 170, 0,  0,  0,   0, 18, 5, 9},
    {740,   590,  30, 0, 520, 245, 170, 0, 10, 50, 100},
};
struct Jingle { const Buzzer::Note *n; uint8_t count; const char *name; };
const Buzzer::Note kJ15[] = {  /* 15 = page 47 Slow Roll (owner 12-21): 37 with the 11-note roll at half speed, chord swell,
 * glide G#3 to C#4, B minor then F# minor (amen), 4.91 s. Notes down to 208 Hz: needs PSC 7. */
    {0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {208, 52, 0, 6, 30, 200, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {220, 52, 0, 6, 30, 200, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {247, 52, 0, 6, 30, 200, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {277, 52, 0, 6, 30, 200, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {294, 52, 0, 6, 30, 200, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {349, 52, 0, 6, 30, 222, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {370, 52, 0, 6, 30, 222, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {415, 52, 0, 6, 30, 222, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {440, 52, 0, 6, 30, 222, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {494, 52, 0, 6, 30, 222, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 28, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {554, 290, 0, 6, 270, 225, 140, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {370, 450, 0, 440, 0, 140, 255, 0, 0, 0, 0, 45, 3, 7, 0, 0},
    {370, 450, 0, 0, 440, 140, 255, 0, 0, 0, 0, 45, 3, 7, 0, 0},
    {0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {277, 1000, 980, 40, 0, 215, 255, 208, 0, 0, 0, 0, 0, 0, 0, 0},
    {247, 700, 0, 0, 0, 215, 230, 0, 0, 0, 0, 45, 3, 7, 0, 0},
    {277, 1150, 0, 0, 950, 194, 150, 0, 0, 0, 0, 45, 5, 8, 0, 0},
};

const Jingle kJingles[] = {
    {kJ1, sizeof(kJ1) / sizeof(kJ1[0]), "arpeggio  E6 G#6 B6 E7, 1.6 s"},
    {kJ2, sizeof(kJ2) / sizeof(kJ2[0]), "chime     B6 E7, 1.5 s"},
    {kJ3, sizeof(kJ3) / sizeof(kJ3[0]), "glide     B6~E7, B7 sparkle, E7 lands, 3.4 s"},
    {kJ4, sizeof(kJ4) / sizeof(kJ4[0]), "timeline  arpeggio, sweep, landing, 3.4 s"},
    {kJ5, sizeof(kJ5) / sizeof(kJ5[0]), "arpeggio slow   gliding, 2.4 s"},
    {kJ6, sizeof(kJ6) / sizeof(kJ6[0]), "arpeggio slower gliding, 3.1 s"},
    {kJ7, sizeof(kJ7) / sizeof(kJ7[0]), "F#m nocturne   scoop, arpeggio, vibrato, echo, 2.0 s"},
    {kJ8, sizeof(kJ8) / sizeof(kJ8[0]), "F#m bloom      chord strike resolves to F#7, 1.9 s"},
    {kJ9, sizeof(kJ9) / sizeof(kJ9[0]), "F#m lead tone  ticks, A C# E# F#, tone opens, 1.9 s"},
    {kJ10, sizeof(kJ10) / sizeof(kJ10[0]), "F#m sweep      swoosh, chord shimmer, echoes, 1.9 s"},
    {kJ11, sizeof(kJ11) / sizeof(kJ11[0]), "F#m theme      short tune, chord tail, 2.4 s"},
    {kJ12, sizeof(kJ12) / sizeof(kJ12[0]), "boot signal    low: letter notes, chord swell, line, tagline, 4.2 s"},
    {kJ13, sizeof(kJ13) / sizeof(kJ13[0]), "boot glint     low: scoop, soft A5, line into chord, 4.2 s"},
    {kJ14, sizeof(kJ14) / sizeof(kJ14[0]), "boot SMS       low: two notes, swell, line, tagline turns major, 4.2 s"},
    {kJ15, sizeof(kJ15) / sizeof(kJ15[0]), "boot 47        slow roll, swell, glide, Bm to F#m amen, 4.9 s"},
};
constexpr uint8_t kJingleCount = sizeof(kJingles) / sizeof(kJingles[0]);

}  // namespace

PA_COLD static void cmdTone(uint8_t argc, char **argv)
{
    if (argc < 2u) {
        Debug::printf("  tone <Hz %u-%u> [ms]\r\n", (unsigned)CFG_BUZ_MIN_HZ, (unsigned)CFG_BUZ_MAX_HZ);
        return;
    }
    const long hz = strtol(argv[1], nullptr, 10);
    const long ms = argc > 2u ? strtol(argv[2], nullptr, 10) : 300;
    if (hz < (long)CFG_BUZ_MIN_HZ || hz > (long)CFG_BUZ_MAX_HZ || ms < (long)CFG_BUZ_TONE_MIN_MS || ms > (long)CFG_BUZ_TONE_MAX_MS) {
        Debug::printf("  out of range\r\n");
        return;
    }
    Buzzer::tone((uint16_t)hz, (uint16_t)ms);
}

bool Buzzer::jingle(uint8_t n)
{
    if (n < 1u || n > kJingleCount) {
        return false;
    }
    play(kJingles[n - 1u].n, kJingles[n - 1u].count);
    return true;
}

PA_COLD static void cmdJingle(uint8_t argc, char **argv)
{
    const long i = argc > 1u ? strtol(argv[1], nullptr, 10) : 0;
    if (i < 1 || i > (long)kJingleCount) {
        for (uint8_t k = 0u; k < kJingleCount; k++) {
            Debug::printf("  jingle %u  %s\r\n", (unsigned)(k + 1u), kJingles[k].name);
        }
        return;
    }
    Buzzer::play(kJingles[i - 1].n, kJingles[i - 1].count);
}

PA_COLD static void cmdBuz(uint8_t argc, char **argv)
{
    if (argc > 1u) {
        const long v = strtol(argv[1], nullptr, 10);
        if (v >= 0 && v <= 255) {
            s_volume = (uint8_t)v;
        }
    }
    Debug::printf("  %s  volume %u  periods %lu  fills %lu  ARR %u  CH3 %u  timer %lu Hz  longest interrupt %lu us\r\n",
                  s_playing ? "playing" : "idle", (unsigned)s_volume, (unsigned long)s_periods,
                  (unsigned long)s_fills, (unsigned)TIM2->ATRLR, (unsigned)TIM2->CH3CVR, (unsigned long)s_timHz,
                  (unsigned long)s_fillUsMax);
}

PA_COLD static void cmdQuiet(uint8_t, char **) { Buzzer::stop(); }

PA_COLD_DATA const Console::Cmd Buzzer::cmds[] = {
    {"tone", "buzzer: tone <Hz> [ms]", cmdTone},
    {"jingle", "buzzer: jingle <n>, no n lists them", cmdJingle},
    {"buz", "buzzer: state; buz <0-255> sets the volume", cmdBuz},
    {"quiet", "buzzer: stop", cmdQuiet},
};
const uint8_t Buzzer::kCmdCount = sizeof(Buzzer::cmds) / sizeof(Buzzer::cmds[0]);
