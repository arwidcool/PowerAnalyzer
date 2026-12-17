#include "pa_irq.h"
#include "board/Setpoints.h"
#include "system/Fmt.h"

#include <stdlib.h>
#include <string.h>

#include "board/Cal.h"
#include "board/CalMath.h"
#include "board/OutCurrent.h"
#include "board/OutputSeq.h"
#include "board/Ovp.h"
#include "board/ProtectLogic.h"
#include "board/Relay.h"
#include "board/Spi2.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

/* The ramp runs in the TIM2 interrupt: its state changes with interrupts off. */
struct Lock {
    uint32_t g;
    Lock()
    {
        __asm volatile("csrr %0, 0x800" : "=r"(g));
        __disable_irq();
    }
    ~Lock() { __asm volatile("csrw 0x800, %0" : : "r"(g)); }
};

/* Bounds for the 32-bit maths (include/fixmath.h): the largest CC_REF the console can ask for, and an OUT+ past
 * full scale (16 V -> VSET above +2.5_VREF, so the code clamps at full scale exactly as before). */
constexpr uint32_t kCcRefMaxUv = CFG_CC_ZERO_UV + CFG_ISET_MAX_MA * CFG_CC_UV_PER_MA;
constexpr uint32_t kVoutMaxMv  = 16000u;

/* DAC8551: SPI mode 1 (data taken on the falling edge), 24-bit frame: 6 don't care, PD1 PD0 = 00, 16 data. */
const Spi2::Device kDac8551 = {PIN_DAC_SYNCH, 0u, 1u, CFG_DAC8551_MAX_HZ};

volatile uint16_t s_vsetSent;      /* last setpoint code fully clocked into the DAC, without the shaping */
volatile uint32_t s_vsetWrites;
volatile uint16_t s_vsetWant;      /* the setpoint being written now (a ramp step) */
uint16_t          s_vsetDac;       /* the DAC code for it: shaped */
uint16_t          s_rampFrom;      /* setpoint when the target last changed: the ramp never goes back under it */
ProtectLogic::VsetShape s_shape;
ProtectLogic::RampRate  s_rampRate;
uint32_t                s_rateUs;
ProtectLogic::ChargeWatch s_charge;
bool              s_raised;        /* the target went up: start the charge watch at the next current reading */
uint32_t          s_rampHolds;     /* times the setpoint was held near OUT+ */
volatile uint16_t s_vsetTarget;    /* where the ramp is going: user code + sense trim */
uint16_t          s_vsetUser;      /* S13: the code the console asked for */
uint16_t          s_userLast;
int32_t           s_trim;          /* S13: remote-sense trim, DAC codes */

void tickOn()
{
    TIM2->CTLR1 |= TIM_CEN;
}

void applyTarget()
{
    Lock l;
    const int32_t t = (int32_t)s_vsetUser + s_trim;
    s_vsetTarget    = s_vsetUser == 0u ? 0u : (uint16_t)(t < 1 ? 1 : (t > 65535 ? 65535 : t));
    s_rampFrom      = s_vsetWant;
    s_raised        = s_raised || s_vsetUser > s_userLast;   /* not for a sense trim step */
    s_userLast      = s_vsetUser;
    tickOn();
}
volatile bool     s_vsetPending;
bool              s_isetArmed;     /* ISET set from the console since power-up */
uint16_t          s_iset;          /* code in the DAC */
uint32_t          s_limitMa;       /* the limit that code gives, calibrated */
uint16_t          s_setCode;       /* asked for, without the cap */
uint32_t          s_setMa;
uint32_t          s_capMa = ProtectLogic::PowerLimit::kNone;
uint16_t          s_capCode;
uint32_t          s_goalMv;        /* what the user asked for, 0 = a raw code */
bool              s_vrefOn;

void vsetDone(const uint8_t *, uint8_t, void *ctx)
{
    s_vsetSent = (uint16_t)((uintptr_t)ctx >> 16);
    s_vsetWrites++;
}

/* Interrupts off: task() and the ramp interrupt both send. */
void vsetTry()
{
    const uint8_t frame[3] = {0x00u, (uint8_t)(s_vsetDac >> 8), (uint8_t)s_vsetDac};
    if (Spi2::start(kDac8551, frame, sizeof(frame), vsetDone,
                    (void *)(uintptr_t)(((uint32_t)s_vsetWant << 16) | s_vsetDac))) {
        s_vsetPending = false;
    }
}

/* F27: VSET codes per ramp tick so the output caps charge at CFG_VSET_RAMP_LIMIT_PCT of the current limit:
 * dV/dt = I / C. Full rate (1 V/ms) once the limit allows it. Not armed: full rate (ISET 0 sources nothing). */
uint32_t rampStep()
{
    if (!s_isetArmed) {
        return CFG_VSET_RAMP_STEP_CODES;
    }
    static uint32_t forMa;
    static uint32_t ready;   /* 0 = not worked out yet. Once per ISET: two divides in an interrupt hold a range change back */
    if (ready == 0u || forMa != s_setMa) {
        const uint32_t ma   = s_setMa;
        const uint32_t step = CFG_VSET_RAMP_STEP_CODES * ma * CFG_VSET_RAMP_LIMIT_PCT / (100u * CFG_OUT_CAP_UF);
        ready   = step == 0u ? 1u : (step > CFG_VSET_RAMP_STEP_CODES ? CFG_VSET_RAMP_STEP_CODES : step);
        forMa   = ma;
    }
    return ready;
}

/* micro-volts for a code on a 2.5 V full scale */
uint32_t codeUv(uint32_t code, uint32_t bits) { return (uint32_t)(((uint64_t)code * CFG_VREF_UV) >> bits); }

PA_COLD void printUv(const char *label, uint32_t uv)
{
    Debug::printf("%s %lu.%06lu V", label, (unsigned long)(uv / 1000000u), (unsigned long)(uv % 1000000u));
}

bool parseCode(uint8_t argc, char **argv, uint8_t idx, uint32_t max, uint32_t &out)
{
    if (argc <= idx) return false;
    char *end = nullptr;
    const unsigned long v = strtoul(argv[idx], &end, 0);
    if (end == argv[idx] || *end != '\0' || v > max) return false;
    out = (uint32_t)v;
    return true;
}

PA_COLD void cmdVref(uint8_t argc, char **argv)
{
    uint32_t v;
    if (parseCode(argc, argv, 1, 1u, v)) {
        digitalWrite(PIN_EN_VREF, v ? HIGH : LOW);
        s_vrefOn = v != 0u;
    }
    Debug::printf("  EN_VREF %s\r\n", s_vrefOn ? "high (reference on)" : "low (reference off)");
}

PA_COLD void cmdVset(uint8_t argc, char **argv)
{
    uint32_t c;
    if (argc >= 3 && parseCode(argc, argv, 2, 65535u, c)) {
        Setpoints::vsetRaw((uint16_t)c);
    } else if (argc >= 2) {
        Debug::printf("  usage: vset raw <0..65535>\r\n");
        return;
    }
    if (s_vsetTarget != s_vsetWant || s_vsetPending) {
        Debug::printf("  VSET ramping %u -> %u (%u codes / %u us)  expect", (unsigned)s_vsetSent,
                      (unsigned)s_vsetTarget, (unsigned)CFG_VSET_RAMP_STEP_CODES, (unsigned)CFG_VSET_RAMP_TICK_US);
    } else {
        Debug::printf("  VSET code %u %s  expect", (unsigned)s_vsetTarget, Spi2::busy() ? "sending" : "sent");
    }
    printUv("", codeUv(s_vsetTarget, CFG_DAC8551_BITS));
    Debug::printf("  (writes %lu, held near OUT+ %lu times, SCK %lu kHz)\r\n", (unsigned long)s_vsetWrites,
                  (unsigned long)s_rampHolds,
                  (unsigned long)(Spi2::sckHz(CFG_DAC8551_MAX_HZ) / 1000u));
}

/* "12.345" -> 12345 (thousandths), no float. False on junk or more than 3 decimals. */
PA_COLD bool parseMilli(const char *s, uint32_t &out)   /* console only */
{
    uint32_t whole = 0u, frac = 0u, digits = 0u;
    bool     dot = false, any = false;
    for (; *s != '\0'; s++) {
        if (*s == '.' && !dot) { dot = true; continue; }
        if (*s < '0' || *s > '9' || whole > 100000u) return false;
        any = true;
        if (dot) {
            if (++digits > 3u) return false;
            frac = frac * 10u + (uint32_t)(*s - '0');
        } else {
            whole = whole * 10u + (uint32_t)(*s - '0');
        }
    }
    while (digits++ < 3u) frac *= 10u;
    out = whole * 1000u + frac;
    return any;
}

/* Nearest DAC code for uv at the DAC output: round(uv x 2^BITS / VREF), clamped to full scale. */
template <uint32_t BITS>
uint32_t uvToCode(uint32_t uv)
{
    const uint32_t c = Fix::mulDivRound<(1u << BITS), CFG_VREF_UV, CFG_VREF_UV>(uv);
    return c > (1u << BITS) - 1u ? (1u << BITS) - 1u : c;
}

uint16_t isetCodeFor(uint32_t ua, bool cal)
{
    if (cal) {
        ua = Cal::isetReqUa(ua);
        ua = ua > CFG_ISET_MAX_MA * 1000u ? CFG_ISET_MAX_MA * 1000u : ua;
    }
    const uint32_t ccRefUv = CFG_CC_ZERO_UV + Fix::mulDiv<CFG_CC_UV_PER_MA, 1000u, CFG_ISET_MAX_MA * 1000u>(ua);
    return (uint16_t)uvToCode<CFG_ISET_DAC_BITS>(Fix::mulDiv<1000000u, CFG_ISET_DIV_PPM, kCcRefMaxUv>(ccRefUv));
}

void isetApply()
{
    const bool capped = s_capMa < s_setMa && s_capCode < s_setCode;
    s_iset    = capped ? s_capCode : s_setCode;
    s_limitMa = capped ? s_capMa : s_setMa;
    DAC_SetChannel1Data(DAC_Align_12b_R, s_iset);   /* DHR12R1: no trigger, the output follows at once */
}

PA_COLD void cmdVout(uint8_t argc, char **argv)
{
    uint32_t mv;
    if (argc < 2 || !parseMilli(argv[1], mv) || mv > CFG_VOUT_MAX_MV) {
        Debug::printf("  usage: vout <0..%u.%03u> V\r\n", (unsigned)(CFG_VOUT_MAX_MV / 1000u),
                      (unsigned)(CFG_VOUT_MAX_MV % 1000u));
        return;
    }
    if (mv != 0u && Relay::discharging()) {
        Debug::print("  refused: discharge on: 'dis 0' first\r\n");
        return;
    }
    Setpoints::vsetMv(mv);
    if (OutputSeq::state() == OutputSeq::St::Off) {
        (void)OutputSeq::setMv(mv);   /* VOLT? and OUTP ON, as for the limit */
    }
    const uint32_t c    = Setpoints::vsetUserCode();
    const uint32_t rate = rampStep() * 1000u / CFG_VSET_RAMP_STEP_CODES;   /* mV/ms at OUT+ */
    Debug::printf("  vout %lu.%03lu V -> VSET code %lu, ramps at %lu.%03lu V/ms\r\n",
                  (unsigned long)(mv / 1000u), (unsigned long)(mv % 1000u), (unsigned long)c,
                  (unsigned long)(rate / 1000u), (unsigned long)(rate % 1000u));
}

PA_COLD void cmdIset(uint8_t argc, char **argv)
{
    uint32_t c;
    if (argc >= 3 && strcmp(argv[1], "ma") == 0) {
        uint32_t ma1000;
        if (!parseMilli(argv[2], ma1000) || ma1000 > CFG_ISET_MAX_MA * 1000u) {
            Debug::printf("  usage: iset ma <0..%u>\r\n", (unsigned)CFG_ISET_MAX_MA);
            return;
        }
        Setpoints::isetSetUa(ma1000);
        OutputSeq::setUa(ma1000);   /* CURR? and OUTP ON use the last one set, here or over SCPI */
    } else if (argc >= 3 && parseCode(argc, argv, 2, (1u << CFG_ISET_DAC_BITS) - 1u, c)) {
        Setpoints::isetRaw((uint16_t)c);
        s_isetArmed = true;
    } else if (argc >= 2) {
        Debug::printf("  usage: iset raw <0..4095> | iset ma <mA>\r\n");
        return;
    }
    const uint32_t uv = codeUv(s_iset, CFG_ISET_DAC_BITS);
    Debug::printf("  ISET code %u  expect", (unsigned)s_iset);
    printUv(" ISET", uv);
    printUv("  CC_REF", Fix::mulDiv<CFG_ISET_DIV_PPM, 1000000u, CFG_VREF_UV>(uv));
    Debug::printf("  (DAC reads %u)\r\n", (unsigned)DAC_GetDataOutputValue(DAC_Channel_1));
}

}  // namespace

bool Setpoints::parseMilli(const char *s, uint32_t &out) { return ::parseMilli(s, out); }

int32_t Setpoints::outUv(uint32_t code)
{
    const uint32_t uv = codeUv(code, CFG_DAC8551_BITS);
    if (uv <= CFG_CV_OFFSET_UV) {
        return 0;
    }
    return Cal::outUvOf(code, (int32_t)Fix::mulDiv<1000000u, CFG_CV_GAIN_PPM, CFG_VREF_UV>(uv - CFG_CV_OFFSET_UV));
}

uint16_t Setpoints::codeUpMv(uint32_t mv)
{
    if (mv == 0u) {
        return 0u;
    }
    constexpr int32_t kCodeUv = (int32_t)((uint64_t)CFG_VREF_UV * 1000000u / CFG_CV_GAIN_PPM >> CFG_DAC8551_BITS);
    return (uint16_t)CalMath::codeUp(outUv, (int32_t)(mv * 1000u) + CFG_VSET_UP_UV, codeForMv(mv), kCodeUv, 65535u);
}

uint16_t Setpoints::codeForMv(uint32_t mv, bool cal)
{
    if (mv == 0u) {
        return 0u;
    }
    int32_t want = (int32_t)(mv * 1000u);   /* uV at OUT+ */
    if (cal) {
        want = Cal::vsetReqUv(want);        /* S14: what to ask the law for */
        want = want < 0 ? 0 : want;
    }
    const uint32_t uv = Fix::mulDiv<CFG_CV_GAIN_PPM, 1000000u, kVoutMaxMv * 1000u>((uint32_t)want) + CFG_CV_OFFSET_UV;   /* VSET */
    return (uint16_t)uvToCode<CFG_DAC8551_BITS>(uv);
}

void Setpoints::isetSetUa(uint32_t ua, bool cal)
{
    ua = ua > CFG_ISET_MAX_MA * 1000u ? CFG_ISET_MAX_MA * 1000u : ua;
    s_setCode = isetCodeFor(ua, cal);
    s_setMa   = (ua + 500u) / 1000u;
    isetApply();
    s_isetArmed = true;
}

void Setpoints::vsetMv(uint32_t mv)
{
    vsetRaw(codeUpMv(mv));
    s_goalMv = mv;
}

uint32_t Setpoints::goalMv() { return s_goalMv; }
int32_t  Setpoints::vsetTrimNow() { return s_trim; }

void Setpoints::vsetRaw(uint16_t code)
{
    s_goalMv   = 0u;
    s_vsetUser = code;   /* task() ramps s_vsetWant to it */
    applyTarget();
}

void Setpoints::vsetTrim(int32_t codes)
{
    s_trim = codes;
    applyTarget();
}

uint16_t Setpoints::vsetUserCode() { return s_vsetUser; }

void Setpoints::vsetNow0()
{
    Lock l;
    s_vsetUser    = 0u;
    s_userLast    = 0u;
    s_goalMv      = 0u;
    s_trim        = 0;
    s_vsetTarget  = 0u;
    s_vsetWant    = 0u;
    s_vsetDac     = 0u;
    s_rampFrom    = 0u;
    s_shape.reset(0u);
    s_rampRate.stop();
    s_charge.on   = false;
    s_raised      = false;
    s_vsetPending = true;
    vsetTry();
    tickOn();   /* sends it if the bus was busy */
}

void Setpoints::isetRaw(uint16_t code)
{
    s_setCode = code;
    s_setMa   = ProtectLogic::maForIsetCode(code);
    isetApply();
}

void Setpoints::isetCap(uint32_t ma)
{
    if (ma == s_capMa) {
        return;
    }
    s_capMa   = ma;
    s_capCode = ma >= CFG_ISET_MAX_MA ? 0xFFFFu : isetCodeFor(ma * 1000u, true);
    isetApply();
}

uint16_t Setpoints::vsetCode() { return s_vsetSent; }
bool     Setpoints::rising() { return s_vsetTarget > s_vsetWant; }

/* S11: every current reading with the LDO on. Near the limit the setpoint stays close to OUT+: the CC loop charges the DUT
 * capacitor and the CV loop takes over with a small step. True: a capacitor is charging, the short guard waits. */
bool Setpoints::moving() { return s_vsetWant != s_vsetTarget; }

bool Setpoints::rampCurrent(uint32_t nowUs, uint32_t ma, uint32_t limitMa)
{
    uint32_t   mv;
    const bool haveOut = Ovp::outMv(mv, CFG_RAMP_OUT_MAX_MS);
    if (!haveOut) {
        s_charge.on = false;
        return false;
    }
    if (s_raised) {
        s_raised = false;
        s_charge.start(nowUs, mv);
    }
    const uint32_t codesPerV = CFG_VSET_RAMP_STEP_CODES * 1000u / (CFG_VSET_RAMP_UV_PER_MS / 1000u * CFG_VSET_RAMP_TICK_US / 1000u);
    const uint32_t out       = codeForMv(mv);
    if (rising()) {
        const uint32_t top = out + codesPerV * CFG_RAMP_LEAD_MV / 1000u;
        Lock l;
        if ((uint32_t)(nowUs - s_rateUs) >= CFG_RAMP_RATE_US) {
            s_rateUs = nowUs;
            if (s_rampRate.sample(ma, limitMa) && top < s_vsetWant && s_vsetWant > s_rampFrom) {
                s_vsetWant = (uint16_t)(top > s_rampFrom ? top : s_rampFrom);
                s_rampHolds++;
            }
        }
    } else {
        Lock l;
        s_rampRate.stop();
    }
    return s_charge.update(nowUs, mv, out + codesPerV * CFG_RAMP_DONE_MV / 1000u >= s_vsetTarget);
}

uint16_t Setpoints::vsetTargetCode() { return s_vsetTarget; }
bool     Setpoints::vsetAtZero() { return s_vsetTarget == 0u && s_vsetWant == 0u && !s_vsetPending && s_vsetSent == 0u; }
bool     Setpoints::isetArmed() { return s_isetArmed; }
uint16_t Setpoints::isetCode() { return s_iset; }
uint32_t Setpoints::limitMa() { return s_limitMa; }
uint32_t Setpoints::setLimitMa() { return s_setMa; }

/* A write the bus refused goes out on the next pass, not only on the next tick. */
void Setpoints::task()
{
    if (s_vsetPending) {
        Lock l;
        if (s_vsetPending) {
            vsetTry();
        }
    }
}

/* One ramp step per CFG_VSET_RAMP_TICK_US. In an interrupt, because the shaping sends more than the setpoint while it
 * rises: a step late in the main loop left that boost on the DAC and OUT+ ran over the OVP window (HW-26 26.26). */
extern "C" void TIM2_IRQHandler(void) PA_IRQ;
extern "C" void TIM2_IRQHandler(void)
{
    TIM2->INTFR = (uint16_t)~TIM_UIF;   /* write 0 to clear */
    Lock l;
    if (s_vsetWant == s_vsetTarget && s_vsetDac == s_vsetWant && s_shape.settled(s_vsetWant)) {
        if (s_vsetPending) {
            vsetTry();
        } else {
            TIM2->CTLR1 &= (uint16_t)~TIM_CEN;   /* settled: no interrupts until the next change */
        }
        return;
    }
    uint32_t step = rampStep();
    if (s_vsetTarget > s_vsetWant) {
        step       = s_rampRate.step(step);
        s_vsetWant = (uint16_t)(((uint32_t)(s_vsetTarget - s_vsetWant) > step) ? s_vsetWant + step : s_vsetTarget);
    } else {
        s_vsetWant = (uint16_t)(((uint32_t)(s_vsetWant - s_vsetTarget) > step) ? s_vsetWant - step : s_vsetTarget);
    }
    s_vsetDac     = s_shape.update(s_vsetWant, !OutCurrent::inLow(), CFG_VSET_RAMP_TICK_US);
    s_vsetPending = true;
    vsetTry();
}

void Setpoints::safe()
{
    vsetNow0();   /* EN_COS is already off (safeState order): no ramp needed */
    isetRaw(0u);
}

PA_COLD Ladder::Status Setpoints::begin()
{
    digitalWrite(PIN_EN_VREF, HIGH);
    pinMode(PIN_EN_VREF, OUTPUT);
    s_vrefOn = true;
    digitalWrite(PIN_DAC_SYNCH, HIGH);   /* chip select idle */
    pinMode(PIN_DAC_SYNCH, OUTPUT);

    pinMode(PIN_ISET, INPUT_ANALOG);
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_DAC, ENABLE);
    DAC_InitTypeDef d;
    DAC_StructInit(&d);
    d.DAC_Trigger      = DAC_Trigger_None;
    d.DAC_OutputBuffer = DAC_OutputBuffer_Enable;
    DAC_Init(DAC_Channel_1, &d);
    DAC_Cmd(DAC_Channel_1, ENABLE);

    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM2, ENABLE);
    static_assert(CFG_HCLK_HZ % CFG_VSET_TIM_HZ == 0u && CFG_HCLK_HZ / CFG_VSET_TIM_HZ <= 65536u, "TIM2 prescaler");
    TIM2->CTLR1     = TIM_URS;   /* only overflow interrupts */
    TIM2->PSC       = (uint16_t)(CFG_HCLK_HZ / CFG_VSET_TIM_HZ - 1u);
    TIM2->ATRLR     = CFG_VSET_RAMP_TICK_US * (CFG_VSET_TIM_HZ / 1000000u) - 1u;
    TIM2->SWEVGR    = TIM_UG;    /* loads PSC */
    TIM2->INTFR     = (uint16_t)~TIM_UIF;
    TIM2->DMAINTENR = TIM_UIE;
    NVIC_EnableIRQ(TIM2_IRQn);

    s_vsetSent = 0xFFFFu;   /* unknown until the first write lands */
    safe();
    return Ladder::WAIT;    /* verify() says OK once VSET 0 is clocked in */
}

PA_COLD Ladder::Status Setpoints::verify(char *detail, size_t n)
{
    if (digitalRead(PIN_EN_VREF) != HIGH || pinModeRead(PIN_DAC_SYNCH) != OUTPUT) {
        Fmt::format(detail, n, "EN_VREF %s, DAC_SYNCH not driven", digitalRead(PIN_EN_VREF) ? "high" : "LOW");
        return Ladder::FAIL;
    }
    if (DAC_GetDataOutputValue(DAC_Channel_1) != s_iset) {
        Fmt::format(detail, n, "ISET DAC reads %u, set %u", (unsigned)DAC_GetDataOutputValue(DAC_Channel_1),
                 (unsigned)s_iset);
        return Ladder::FAIL;
    }
    if (s_vsetPending || Spi2::busy() || s_vsetWrites == 0u) {
        Fmt::format(detail, n, "VSET write not clocked out on SPI2");
        return Ladder::WAIT;
    }
    Fmt::format(detail, n, "VREF on, VSET %u (no readback), ISET %u", (unsigned)s_vsetSent, (unsigned)s_iset);
    return Ladder::OK;
}

PA_COLD_DATA const Console::Cmd Setpoints::cmds[] = {
    {"vref", "vref [0|1]: 2.5 V reference enable", cmdVref},
    {"vset", "vset raw <code>: VSET DAC8551, 0..65535", cmdVset},
    {"iset", "iset raw <code> | iset ma <mA>: CC limit DAC, uncalibrated", cmdIset},
    {"vout", "vout <V>: output setpoint, ramped", cmdVout},
};
const uint8_t Setpoints::kCmdCount = (uint8_t)(sizeof(Setpoints::cmds) / sizeof(Setpoints::cmds[0]));
