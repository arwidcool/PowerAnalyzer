#include "pa_irq.h"
#include "board/Setpoints.h"
#include "system/Fmt.h"

#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "board/StreamCorr.h"
#include "board/Cal.h"
#include "board/DacSlot.h"
#include "board/CalMath.h"
#include "board/CcDamp.h"
#include "board/PassMeter.h"
#include "board/CcMark.h"
#include "board/CcTrim.h"
#include "board/LowLift.h"
#include "board/MoveWait.h"
#include "board/OutCurrent.h"
#include "board/OutputSeq.h"
#include "board/Ovp.h"
#include "board/ProtectLogic.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "board/SourceMode.h"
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
StreamCorr::Starts s_starts;
bool              s_rest = true;   /* no move since the setpoint stood still */
volatile uint16_t s_vsetWant;      /* the setpoint being written now (a ramp step) */
uint16_t          s_vsetGoal;      /* the DAC code for it: shaped */
uint16_t          s_vsetDac;       /* on the way there, one part of CFG_VSET_SUB at a time: what is sent */
uint16_t          s_vsetFrom;      /* where this tick started */
uint8_t           s_subK = CFG_VSET_SUB, s_subN;   /* parts of a tick (console: vset sub) */
uint8_t           s_subUs = CFG_VSET_RAMP_TICK_US / CFG_VSET_SUB;
uint32_t          s_subInv = 65536u * CFG_VSET_SUB / CFG_VSET_RAMP_TICK_US + 1u;   /* 1 / s_subUs */
uint32_t          s_partUs;        /* the time up to which parts are done: an interrupt that waited longer than a part swallows the next one */
bool              s_stood = true;  /* the timer stood still */
bool              s_snap;          /* the next tick goes there at once */
bool              s_dipNow = true, s_dipSnap = true;   /* the way back from the dip starts with the range change; ... in one piece ('vset dip') */
int16_t           s_dipKick = CFG_DIP_KICK;       /* codes on top in the first tick of the way back */
bool              s_kickNow;
uint16_t          s_rampFrom;      /* setpoint when the target last changed: the ramp never goes back under it */
ProtectLogic::VsetShape s_shape;
ProtectLogic::RampRate  s_rampRate;
uint32_t                s_chargeMs;      /* the ramp last had something on the posts */
bool                    s_charged;
ProtectLogic::RampEase  s_ease;
ProtectLogic::RampPark  s_park;
uint32_t                s_rateUs;
ProtectLogic::ChargeWatch s_charge;
bool              s_raised;        /* the target went up: start the charge watch at the next current reading */
uint32_t          s_rampHolds;     /* times the setpoint was held near OUT+ */
volatile uint16_t s_vsetTarget;    /* where the ramp is going: user code + sense trim */
uint16_t          s_vsetUser;      /* S13: the code the console asked for */
uint16_t          s_userLast;
Dip               s_dip;           /* a rise out of LOW: the setpoint goes down first */
bool              s_fallSlow;      /* a small fall: slow, so the 47 uF's current stays in MID */
int32_t           s_trim;          /* S13: remote-sense trim, DAC codes */

void tickOn()
{
    TIM2->CTLR1 |= TIM_CEN;
}

/* CC mode: OUT+ codes x 16 under which the current limit has the output. A raw code has no voltage: no CC logic. */
volatile uint32_t s_ccBelow;
volatile uint32_t s_heldBelow;       /* the same while the limit holds a rising setpoint back, 0 = it does not */

volatile Setpoints::TickFn s_tick;   /* a sequence runs: called every tick, the timer stays on */
volatile bool     s_mode;            /* battery or sequence owns the setpoint */
bool              s_gentle;          /* the zero sweep: the 47 uF's current stays in LOW */
bool              s_linear;          /* battery: rises and falls alike, or a setpoint that dithers creeps up */

void modeEnd()   /* under Lock */
{
    s_mode   = false;
    s_tick   = nullptr;
    s_linear = false;
    s_gentle = false;
}

void liftEnd();

void applyTarget()
{
    Lock l;
    liftEnd();   /* a new set voltage: no wave on top of a ramp */
    const int32_t t = (int32_t)s_vsetUser + s_trim;
    s_vsetTarget    = s_vsetUser == 0u ? 0u : (uint16_t)(t < 1 ? 1 : (t > 65535 ? 65535 : t));
    if (s_dip.on) {
        s_dip.on   = false;
        s_vsetWant = s_dip.from;
    }
    s_rampFrom      = s_vsetWant;
    s_park.on       = false;
    s_raised        = s_raised || s_vsetUser > s_userLast;   /* not for a sense trim step */
    s_userLast      = s_vsetUser;
    const int32_t d = (int32_t)s_vsetTarget - (int32_t)s_vsetWant;
    s_fallSlow      = d < 0 && d >= -(int32_t)CFG_FALL_SLOW_CODES && !s_linear && (!s_mode || CFG_SEQ_FALL_SLOW);
    if (!s_gentle && (d > (int32_t)CFG_MOVE_RANGE_CODES || d < -(int32_t)CFG_MOVE_RANGE_CODES)) {
        /* before the first DAC write. A battery falls because its load draws: 50 times what the 47 uF gives back at most */
        RangeCmp::moveStart(d > 0, s_fallSlow || (s_linear && d < 0), s_mode);
        if (d > 0 && RangeCmp::moveWaits()) {
            s_dip.start(s_vsetWant);
        }
    }
    tickOn();
}
volatile bool     s_vsetPending;
volatile uint16_t s_sag;           /* codes under the setpoint, asked for ... */
uint16_t          s_sagNow;        /* ... and where it is: goes through the shaping as the setpoint does */
uint8_t           s_sendEach, s_sendN;   /* ramp ticks per DAC write, 0 = by the way it goes (console: vset each) */
bool              s_isetArmed;     /* ISET set from the console since power-up */
uint16_t          s_iset;          /* code in the DAC */
uint32_t          s_limitMa;       /* the limit that code gives, calibrated */
uint16_t          s_setCode;       /* asked for, without the cap */
uint32_t          s_setMa;
uint32_t          s_capMa = ProtectLogic::PowerLimit::kNone;
uint16_t          s_capCode;
uint32_t          s_goalMv;        /* what the user asked for, 0 = a raw code */
bool              s_vrefOn;
CcDamp            s_cc;
CcWake            s_wake;
volatile uint32_t s_wakeHigh, s_wakeMid, s_armHigh, s_armMid;   /* the limit and a little, codes x 16 of either range; 0 = never */
bool              s_wakeOn = true;
uint32_t          s_wakes;
volatile uint32_t s_ccV, s_ccMark;   /* the last OUT+ and the mark it was held against, codes x 16 (console) */
CcMark            s_mark;          /* the mark while battery or sequence moves the setpoint */
LimitRamp         s_isetRamp;
volatile uint16_t s_isetBase;      /* s_iset with the correction, without the damping */
volatile uint16_t s_isetOut;       /* in the DAC */
int32_t           s_ccCap;         /* largest damping term, codes */
uint16_t          s_ccGain = CFG_CC_GAIN_MA_V, s_ccSteep = CFG_CC_STEEP_MA_V, s_ccCapPct = CFG_CC_CAP_PCT;
bool              s_ccTrimOn = true, s_isetCal;   /* s_isetCal: the limit went through Cal, not a calibration step */
CcTrim            s_ccTrim;
uint32_t          s_setUa, s_limitN;   /* s_limitN: limit changes of a sequence */
LowLift           s_lift;
int32_t           s_liftNow;        /* codes on top of s_vsetDac in the DAC. The setpoint (s_vsetWant, vsetCode()) knows nothing of it */
volatile bool     s_liftOut;       /* until the DAC is back on the setpoint: TIM5 sends */
bool              s_liftOn = true;  /* 'vset lift 0|1' */
uint32_t          s_lifts;

void vsetDone(const uint8_t *, uint8_t, void *ctx)
{
    s_vsetSent = (uint16_t)((uintptr_t)ctx >> 16);
    s_vsetWrites++;
}

/* Interrupts off: task() and the ramp interrupt both send. */
void vsetTry()
{
    const int32_t  up  = (int32_t)s_vsetDac + s_liftNow;   /* start() left room at the top */
    const uint16_t dac = (uint16_t)(s_liftNow == 0 ? s_vsetDac : up < 1 ? 1 : up > 65535 ? 65535 : up);
    const uint8_t  frame[3] = {0x00u, (uint8_t)(dac >> 8), (uint8_t)dac};
    if (Spi2::start(kDac8551, frame, sizeof(frame), vsetDone,
                    (void *)(uintptr_t)(((uint32_t)s_vsetWant << 16) | s_vsetDac))) {
        s_vsetPending = false;
    }
}

/* Every CFG_CC_TICK_US while the wave runs, and until its last value is out */
void liftTick()
{
    Lock l;
    if (s_lift.on()) {
        s_liftNow     = s_lift.next();
        s_vsetPending = true;
    }
    if (s_vsetPending) {
        vsetTry();
    }
    s_liftOut = s_lift.on() || s_liftNow != 0 || s_vsetPending;
}

/* Under Lock */
void liftEnd()
{
    s_lift.stop();
    if (s_liftNow != 0) {
        s_liftNow     = 0;
        s_vsetPending = true;
        vsetTry();   /* the bus busy: TIM5 sends it, 25 us later at most */
    }
}

/* F27: VSET codes per ramp tick so the output caps charge at CFG_VSET_RAMP_LIMIT_PCT of the current limit:
 * dV/dt = I / C. Full rate once the limit allows it. Not armed: full rate (ISET 0 sources nothing). */
uint32_t rampStep()
{
    if (!s_isetArmed) {
        return CFG_VSET_RAMP_STEP_CODES;
    }
    static uint32_t forMa;
    static uint32_t ready;   /* 0 = not worked out yet. Once per ISET: two divides in an interrupt hold a range change back */
    if (ready == 0u || forMa != s_setMa) {
        const uint32_t ma   = s_setMa;
        const uint32_t step = CFG_VSET_RAMP_STEP_CODES * ma * CFG_VSET_RAMP_LIMIT_PCT * 10u /
                              (CFG_OUT_CAP_UF * (CFG_VSET_RAMP_UV_PER_MS / 1000u));
        ready   = step == 0u ? 1u : (step > CFG_VSET_RAMP_STEP_CODES ? CFG_VSET_RAMP_STEP_CODES : step);
        forMa   = ma;
    }
    return ready;
}

/* One tick of the way down before a rise. false = it is over: MID has the range, the rise starts where the setpoint was. */
bool dipStep()
{
    uint16_t   want = s_vsetWant;
    const bool down = s_dip.step(want, RangeCmp::moveWaits());
    s_vsetWant      = want;
    if (!down) {
        RangeCmp::moveNow();     /* nothing when the range has changed */
        s_shape.reset(want);     /* back without the shaping: it is no rise */
        s_snap    = s_dipSnap;
        s_kickNow = s_dipKick != 0;
    }
    return down;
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
    if (argc >= 3 && strcmp(argv[1], "raw") == 0 && parseCode(argc, argv, 2, 65535u, c)) {
        Setpoints::vsetRaw((uint16_t)c);
    } else if (argc >= 3 && strcmp(argv[1], "each") == 0 && parseCode(argc, argv, 2, 8u, c) && c != 0u) {
        s_sendEach = (uint8_t)c;
    } else if (argc >= 3 && strcmp(argv[1], "sub") == 0 && parseCode(argc, argv, 2, 10u, c) && c != 0u && CFG_VSET_RAMP_TICK_US % c == 0u) {
        Lock l;
        s_subK       = (uint8_t)c;
        s_subUs      = (uint8_t)(CFG_VSET_RAMP_TICK_US / c);
        s_subInv     = 65536u * c / CFG_VSET_RAMP_TICK_US + 1u;
        s_subN       = 0u;
        TIM2->ATRLR  = CFG_VSET_RAMP_TICK_US / c * (CFG_VSET_TIM_HZ / 1000000u) - 1u;
        TIM2->CNT    = 0u;
    } else if (argc >= 5 && strcmp(argv[1], "dip") == 0) {   /* bench: now 0|1, one piece 0|1, codes on top */
        s_dipNow  = argv[2][0] == '1';
        s_dipSnap = argv[3][0] == '1';
        s_dipKick = (int16_t)strtol(argv[4], nullptr, 0);
    } else if (argc >= 3 && strcmp(argv[1], "lift") == 0 && parseCode(argc, argv, 2, 1u, c)) {
        s_liftOn = c != 0u;
        Debug::printf("  lift %u, %lu so far\r\n", (unsigned)c, (unsigned long)s_lifts);
        return;
    } else if (argc >= 3 && strcmp(argv[1], "ease") == 0 && parseCode(argc, argv, 2, 1000u, c)) {
        s_ease.a = c;
    } else if (argc >= 2) {
        Debug::printf("  usage: vset raw <0..65535> | each <1..8> | sub <1|2|4|5|10> | ease <0..1000> | lift <0|1>\r\n");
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

/* The output starts into 0 V: the limit at 0 until the ramp, then up over 1 ms. Small limits only gain: 20 mA into a wire 0.04 instead
 * of 0.2 A. Slower for the large ones too made every start 27 to 125 ms longer: taken out [V] 26.891 */
bool s_startOn = true, s_startHold;
bool s_capSoft;   /* the cap is Fold back, not a protection: down over 1 ms. At once the current fell to -0.07 A, stood at 0 for 0.15 ms and ran to 0.18 [V] 26.885 */

void isetApply(bool now = false)
{
    Lock       l;   /* a sequence step sets the limit in the ramp interrupt */
    const bool capped = s_capMa < s_setMa && s_capCode < s_setCode;
    s_iset    = capped ? s_capCode : s_setCode;
    s_limitMa = capped ? s_capMa : s_setMa;
    int32_t c = (int32_t)s_iset;
    if (s_iset != 0u && s_isetCal) {
        c += (s_ccTrim.ua() * CFG_CC_CODE_UA_Q16 + 32768) >> 16;
        c = c < 0 ? 0 : c > (int32_t)((1u << CFG_ISET_DAC_BITS) - 1u) ? (int32_t)((1u << CFG_ISET_DAC_BITS) - 1u) : c;
    }
    const int32_t cap = (int32_t)((s_limitMa < CFG_CC_CAP_MA * 100u / s_ccCapPct ? s_limitMa : CFG_CC_CAP_MA * 100u / s_ccCapPct) * s_ccCapPct * 10u * CFG_CC_CODE_UA_Q16 >> 16);
    s_ccCap    = cap;
    /* 0.4 mV per mA in HIGH, 40 in MID, zero at 50.08 mV, 38.147 uV a code */
    const bool     w  = s_wakeOn && s_iset != 0u && s_isetCal;
    const uint32_t up = s_limitMa * 101u / 100u + CFG_CC_WAKE_OVER_MA;
    s_wakeHigh = w ? 21005u + up * 168u : 0u;
    s_wakeMid  = w && s_limitMa < 40u ? 21005u + up * 16777u : 0u;
    const uint32_t dn = s_limitMa * 96u / 100u;
    s_armHigh  = 21005u + dn * 168u;
    s_armMid   = 21005u + (dn < 40u ? dn : 60u) * 16777u;   /* MID cannot read a limit over it: always under */
    if (s_startHold) {   /* 1, not 0: from 0 LimitRamp jumps */
        c = 1;
        now = true;
    }
    s_isetRamp.to((uint16_t)c, now || !s_isetCal || (capped && !s_capSoft && c < (int32_t)s_isetBase));
    s_isetBase = s_isetRamp.at();   /* TIM5 takes it on from here */
    s_isetOut  = s_isetBase;
    DAC_SetChannel1Data(DAC_Align_12b_R, s_isetOut);   /* DHR12R1: no trigger, the output follows at once */
}

void isetBuffer(bool on)
{
    Lock l;
    DAC->CTLR = on ? DAC->CTLR & ~DAC_BOFF1 : DAC->CTLR | DAC_BOFF1;
}

PA_COLD void printCc()
{
    char a[12];
    Debug::printf("  CC: %s, damping %u mA/V, limit correction %s %s mA, DAC %u, buffer %s\r\n",
                  s_cc.ticks() != 0u ? "in CC" : "not in CC", (unsigned)s_ccGain, s_ccTrimOn ? "on" : "off",
                  Debug::fixed(a, sizeof(a), s_ccTrim.ua(), 3), (unsigned)s_isetOut, (DAC->CTLR & DAC_BOFF1) != 0u ? "off" : "on");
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
    if (mv > OutputSeq::maxMv() || SourceMode::active()) {
        Debug::print(SourceMode::active() ? "  refused: battery or sequence on\r\n" : "  refused: over the voltage ceiling\r\n");
        return;
    }
    Setpoints::vsetMv(mv);
    if (OutputSeq::state() == OutputSeq::St::Off) {
        (void)OutputSeq::setMv(mv);   /* VOLT? and OUTP ON, as for the limit */
    }
    const uint32_t c    = Setpoints::vsetUserCode();
    const uint32_t full = rampStep(), step = s_fallSlow && full > CFG_FALL_SLOW_STEP ? CFG_FALL_SLOW_STEP : full;
    const uint32_t rate = step * (CFG_VSET_RAMP_UV_PER_MS / 1000u) / CFG_VSET_RAMP_STEP_CODES;   /* mV/ms at OUT+ */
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
        if (ma1000 > OutputSeq::maxUa() || SourceMode::sequence()) {
            Debug::print(SourceMode::sequence() ? "  refused: sequence on\r\n" : "  refused: over the current ceiling\r\n");
            return;
        }
        Setpoints::isetSetUa(ma1000);
        OutputSeq::setUa(ma1000);   /* CURR? and OUTP ON use the last one set, here or over SCPI */
    } else if (argc >= 3 && strcmp(argv[1], "wake") == 0 && parseCode(argc, argv, 2, 1u, c)) {
        s_wakeOn = c != 0u;
        isetApply();
        Debug::printf("  wake %u, ticks %lu, calm %lu, OUT+ %lu, mark %lu\r\n", (unsigned)c, (unsigned long)s_wakes, (unsigned long)s_wake.calm(), (unsigned long)s_ccV, (unsigned long)s_ccMark);
    } else if (argc >= 3 && strcmp(argv[1], "damp") == 0 && parseCode(argc, argv, 2, CFG_CC_GAIN_MAX_MA_V, c)) {
        s_ccGain = (uint16_t)c;
    } else if (argc >= 3 && strcmp(argv[1], "steep") == 0 && parseCode(argc, argv, 2, 700u, c)) {
        s_ccSteep = (uint16_t)c;
    } else if (argc >= 3 && strcmp(argv[1], "cap") == 0 && parseCode(argc, argv, 2, 100u, c) && c != 0u) {
        s_ccCapPct = (uint16_t)c;
        isetApply();
    } else if (argc >= 3 && strcmp(argv[1], "trim") == 0 && parseCode(argc, argv, 2, 1u, c)) {
        s_ccTrimOn = c != 0u;
        s_ccTrim.clear();
        isetApply();
    } else if (argc >= 3 && strcmp(argv[1], "start") == 0 && parseCode(argc, argv, 2, 1u, c)) {
        s_startOn = c != 0u;
    } else if (argc >= 3 && strcmp(argv[1], "buf") == 0 && parseCode(argc, argv, 2, 1u, c)) {
        isetBuffer(c != 0u);
    } else if (argc >= 3 && strcmp(argv[1], "raw") == 0 && parseCode(argc, argv, 2, (1u << CFG_ISET_DAC_BITS) - 1u, c)) {
        Setpoints::isetRaw((uint16_t)c);
        s_isetArmed = true;
    } else if (argc >= 2) {
        Debug::printf("  usage: iset raw <0..4095> | ma <mA> | damp <mA/V> | trim <0|1> | start <0|1> | buf <0|1>\r\n");
        return;
    }
    const uint32_t uv = codeUv(s_iset, CFG_ISET_DAC_BITS);
    Debug::printf("  ISET code %u  expect", (unsigned)s_iset);
    printUv(" ISET", uv);
    printUv("  CC_REF", Fix::mulDiv<CFG_ISET_DIV_PPM, 1000000u, CFG_VREF_UV>(uv));
    Debug::printf("  (DAC reads %u)\r\n", (unsigned)DAC_GetDataOutputValue(DAC_Channel_1));
    printCc();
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

uint16_t Setpoints::codeUpUv(uint32_t uv)   /* a battery every ms, a voltage asked for, a step prepared: never in an interrupt */
{
    if (uv == 0u) {
        return 0u;
    }
    constexpr int32_t kCodeUv = (int32_t)((uint64_t)CFG_VREF_UV * 1000000u / CFG_CV_GAIN_PPM >> CFG_DAC8551_BITS);
    return (uint16_t)CalMath::codeUp(outUv, (int32_t)uv + CFG_VSET_UP_UV, codeForUv(uv), kCodeUv, 65535u);
}

uint16_t Setpoints::codeForMv(uint32_t mv, bool cal) { return lawCode(mv * 1000u, cal); }
uint16_t Setpoints::codeForUv(uint32_t uv) { return lawCode(uv, true); }
uint16_t Setpoints::isetCodeUa(uint32_t ua) { return isetCodeFor(ua, true); }

uint16_t Setpoints::lawCode(uint32_t at, bool cal)
{
    if (at == 0u) {
        return 0u;
    }
    int32_t want = (int32_t)at;   /* uV at OUT+ */
    if (cal) {
        want = Cal::vsetReqUv(want);        /* S14: what to ask the law for */
        want = want < 0 ? 0 : want;
    }
    const uint32_t uv = Fix::mulDiv<CFG_CV_GAIN_PPM, 1000000u, kVoutMaxMv * 1000u>((uint32_t)want) + CFG_CV_OFFSET_UV;   /* VSET */
    return (uint16_t)uvToCode<CFG_DAC8551_BITS>(uv);
}

PA_COLD void Setpoints::isetSetUa(uint32_t ua, bool cal, bool now)   /* a limit asked for: never in an interrupt */
{
    ua = ua > CFG_ISET_MAX_MA * 1000u ? CFG_ISET_MAX_MA * 1000u : ua;
    s_setCode = isetCodeFor(ua, cal);
    s_setMa   = (ua + 500u) / 1000u;
    s_setUa   = ua;
    s_isetCal = cal;
    isetApply(now);
    s_isetArmed = true;
}

void Setpoints::vsetMv(uint32_t mv)
{
    vsetRaw(codeUpMv(mv));
    s_goalMv = mv;
    s_ccBelow = mv > CFG_CC_OUT_UNDER_MV ? ((mv - CFG_CC_OUT_UNDER_MV) * CFG_CC_CODE16_MV_Q10) >> 10 : 0u;
}

/* As vsetMv, but so slowly that LOW reads the move. Until the next setpoint of any kind. */
PA_COLD void Setpoints::vsetGentle(uint32_t mv)
{
    const uint16_t code = codeUpMv(mv);
    Lock l;
    modeEnd();
    s_gentle   = true;
    s_goalMv   = mv;
    s_ccBelow  = 0u;
    s_vsetUser = code;
    applyTarget();
}

PA_COLD void Setpoints::vsetJump(uint32_t mv)
{
    const uint16_t code = codeForMv(mv);
    Lock l;
    modeEnd();
    liftEnd();
    s_goalMv     = 0u;
    s_ccBelow    = 0u;
    s_vsetUser   = code;
    s_userLast   = code;
    s_vsetTarget = code;
    s_vsetWant   = code;
    s_rampFrom   = code;
    s_shape.reset(code);
    s_snap       = true;
    tickOn();   /* sends it */
}

bool     Setpoints::vsetGentleOn() { return s_gentle; }
bool     Setpoints::vsetMoving() { return s_vsetWant != s_vsetTarget; }
uint32_t Setpoints::goalMv() { return s_goalMv; }
int32_t  Setpoints::vsetTrimNow() { return s_trim; }

void Setpoints::vsetRaw(uint16_t code)
{
    {
        Lock l;
        modeEnd();
    }
    s_goalMv   = 0u;
    s_ccBelow  = 0u;
    s_vsetUser = code;   /* task() ramps s_vsetWant to it */
    applyTarget();
}

PA_COLD void Setpoints::modeBegin(TickFn tick, bool linear)
{
    const uint16_t c1 = codeForMv(1000u), c2 = codeForMv(CFG_BATT_MAX_UV / 1000u);
    const uint32_t m1 = (uint32_t)outUv(c1) / 1000u, m2 = (uint32_t)outUv(c2) / 1000u;
    CcMark         mark;
    mark.line(c1, m1, c2, m2);
    Lock l;
    s_goalMv  = 0u;   /* board/Sense keeps out: a set voltage that moves is not its business */
    s_ccBelow = 0u;   /* CcMark follows the setpoint instead: one that stands still would show CC on every step down */
    s_mark = mark;
    s_mark.reset(s_vsetWant);
    s_linear = linear;
    s_mode   = true;
    s_tick   = tick;
    tickOn();
}

PA_COLD void Setpoints::modeStop()
{
    Lock l;
    modeEnd();
}

bool Setpoints::modeOn() { return s_mode; }

bool Setpoints::modeSet(uint16_t code, bool rise)
{
    Lock l;
    if (!s_mode) {
        return false;
    }
    if (code == s_vsetUser) {
        return true;
    }
    const uint16_t from = s_rampFrom;
    const bool     up   = code > s_vsetUser;
    /* applyTarget arms the charge watch only for a rise asked for, and not again while one is open: one that ran out with
     * OUT+ still low (a short) stays open, so a square wave cannot keep the short guard waiting */
    s_userLast = rise && up && !s_charge.on ? s_vsetUser : 0xFFFFu;
    s_vsetUser = code;
    applyTarget();
    if (!rise && from < s_rampFrom) {
        s_rampFrom = from;   /* one rise in many small steps: the hold-back at the current limit reaches down to its start */
    }
    return true;
}

void Setpoints::modeLimit(uint16_t code, uint32_t ua)
{
    Lock l;
    if (s_mode) {
        s_limitN += code != s_setCode;
        s_setCode   = code;
        s_setMa     = (ua + 500u) / 1000u;
        s_setUa     = ua;
        s_isetCal   = true;
        s_isetArmed = true;
        isetApply();
    }
}

PA_COLD void Setpoints::sag(uint32_t mv)   /* only as a fixed range is left under load */
{
    const uint32_t at = s_goalMv != 0u ? s_goalMv : 5000u;   /* raw code: the slope is the same */
    const uint16_t c  = mv == 0u ? 0u : (uint16_t)(codeForMv(at) - codeForMv(at > mv ? at - mv : 0u));
    Lock           l;
    liftEnd();
    s_sag = c;
    tickOn();
}

bool Setpoints::lift(uint32_t ua)
{
    Lock l;
    if (!s_liftOn || s_liftOut || s_vsetPending || s_vsetWant != s_vsetTarget || s_sag != 0u || s_sagNow != 0u || !DacSlot::on() ||
        !s_lift.start(s_vsetDac, ua)) {
        return false;   /* DacSlot off: every write would cost samples */
    }
    s_liftOut  = true;
    s_lifts++;
    TIM5->CNT  = 0u;   /* the next value a whole tick from now */
    liftTick();
    return true;
}

void Setpoints::liftStop()
{
    if (s_liftOut) {
        Lock l;
        liftEnd();
    }
}

void Setpoints::vsetTrim(int32_t codes)
{
    Lock l;   /* a sequence moves the set voltage from its interrupt */
    s_trim = codes;
    applyTarget();
}

uint16_t Setpoints::vsetUserCode() { return s_vsetUser; }

void Setpoints::vsetNow0()
{
    Lock l;
    if (s_vsetWant != 0u) {
        s_starts.put(Acq::place(), true);   /* switch-off: OUT+ falls from here on, no ramp */
    }
    modeEnd();
    s_vsetUser    = 0u;
    s_userLast    = 0u;
    s_goalMv      = 0u;
    s_ccBelow     = 0u;
    s_trim        = 0;
    s_sag         = 0u;
    s_sagNow      = 0u;
    s_vsetTarget  = 0u;
    s_vsetWant    = 0u;
    s_vsetGoal    = 0u;
    s_vsetDac     = 0u;
    s_vsetFrom    = 0u;
    s_subN        = 0u;
    s_rampFrom    = 0u;
    s_dip.on      = false;
    s_park.on     = false;
    s_heldBelow   = 0u;
    s_shape.reset(0u);
    s_rampRate.stop();
    s_charge.on   = false;
    s_raised      = false;
    s_lift.stop();
    s_liftNow     = 0;
    s_vsetPending = true;
    vsetTry();
    tickOn();   /* sends it if the bus was busy */
}

void Setpoints::isetRaw(uint16_t code)
{
    s_setCode = code;
    s_setMa   = ProtectLogic::maForIsetCode(code);
    s_setUa   = s_setMa * 1000u;
    s_isetCal = false;
    isetApply();
}

PA_COLD void Setpoints::isetStart(bool hold)
{
    hold = hold && s_startOn;
    if (hold != s_startHold) {
        s_startHold = hold;
        isetApply();
    }
}

void Setpoints::isetCap(uint32_t ma, bool soft)
{
    s_capSoft = soft;
    if (ma == s_capMa) {
        return;
    }
    s_capMa   = ma;
    s_capCode = ma >= CFG_ISET_MAX_MA ? 0xFFFFu : isetCodeFor(ma * 1000u, true);
    isetApply();
}

uint16_t Setpoints::vsetCode() { return s_vsetSent; }
void Setpoints::rangeTaken()
{
    if (s_dipNow && s_dip.on) {   /* the LDO stands off until the setpoint is back: at once, not with the next tick */
        s_subN    = 0xFEu;
        TIM2->CNT = 0u;
        NVIC_SetPendingIRQ(TIM2_IRQn);
    }
}
uint16_t Setpoints::startIn(uint32_t first) { return s_starts.in(first); }
bool     Setpoints::justCharged()
{
    s_charged = s_charged && millis() - s_chargeMs < CFG_SOFT_TAIL_MS;
    return s_charged;
}
bool     Setpoints::rising() { return s_vsetTarget > s_vsetWant; }
bool     Setpoints::slowFall() { return s_fallSlow; }

/* S11: every current reading with the LDO on. Near the limit the setpoint stays close to OUT+: the CC loop charges the DUT
 * capacitor and the CV loop takes over with a small step. True: a capacitor is charging, the short guard waits. */
bool Setpoints::inCc(uint32_t outMv)
{
    if (!s_isetCal) {
        return false;   /* a calibration step */
    }
    if (Acq::running()) {
        return s_cc.ticks() != 0u;
    }
    /* no sample stream: the damping stands still. A battery or a sequence has no fixed mark */
    const uint32_t below = s_mode || s_isetBase == 0u ? 0u : s_vsetWant == s_vsetTarget ? s_ccBelow : s_heldBelow;
    return (outMv * CFG_CC_CODE16_MV_Q10) >> 10 < below;
}
bool Setpoints::ccHolds() { return s_cc.ticks() >= CFG_CC_HOLDS_TICKS; }
bool Setpoints::moving() { return s_vsetWant != s_vsetTarget && !s_park.on; }   /* a ramp the limit holds does not move */

bool Setpoints::rampCurrent(uint32_t nowUs, uint32_t ma, uint32_t limitMa)
{
    uint32_t   mv;
    const bool haveOut = Ovp::outMv(mv, CFG_RAMP_OUT_MAX_MS);
    if (!haveOut) {
        s_charge.on = false;
        s_park.stop(nowUs);
        s_heldBelow = 0u;
        return false;
    }
    if (s_raised && !s_dip.on) {
        s_raised = false;
        s_charge.start(nowUs, mv);
    }
    const uint32_t codesPerV = CFG_VSET_RAMP_STEP_CODES * 1000u / (CFG_VSET_RAMP_UV_PER_MS / 1000u * CFG_VSET_RAMP_TICK_US / 1000u);
    const uint32_t out       = codeForMv(mv);
    if (rising() && !s_dip.on) {   /* on the way down first the rate and the watch stand still */
        const uint32_t top = out + codesPerV * CFG_RAMP_LEAD_MV / 1000u;
        Lock l;
        if ((uint32_t)(nowUs - s_rateUs) >= CFG_RAMP_RATE_US) {
            s_rateUs = nowUs;
            const bool     near = s_rampRate.sample(ma, limitMa, mv, s_vsetWant > out ? (s_vsetWant - out) * 1000u / codesPerV : 0u);
            if (s_rampRate.seen) {
                s_charged  = true;
                s_chargeMs = millis();
            }
            const uint32_t want = s_vsetWant;
            const uint32_t m    = s_park.mean(mv);
            const bool     was  = s_park.on;
            const bool     park = s_park.update(nowUs, near && want >= codeForMv(m + CFG_RAMP_AHEAD_MV), m);
            /* the limit has the output before the setpoint is at its target: CC needs its damping here too [V] 26.546 */
            s_heldBelow = s_park.held ? ((m + CFG_RAMP_HELD_MV) * CFG_CC_CODE16_MV_Q10) >> 10 : 0u;
            if (!(park && was) && near && top < want && want > s_rampFrom) {
                s_vsetWant = (uint16_t)(top > s_rampFrom ? top : s_rampFrom);
                s_rampHolds++;
            }
            if (was && !s_park.on) {   /* the limit let go: the ramp goes on */
                RangeCmp::moveStart(true, false, true);
            }
        }
    } else {
        Lock l;
        s_rampRate.stop();
        s_park.stop(nowUs);
        s_heldBelow = 0u;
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

/* The DAC code k parts of s_subK behind the start of this tick */
inline uint16_t partOf(uint32_t k)
{
    return (uint16_t)((int32_t)s_vsetFrom + ((int32_t)s_vsetGoal - (int32_t)s_vsetFrom) * (int32_t)k / (int32_t)s_subK);
}

inline void subStep()
{
    Lock l;
    if (s_vsetDac == s_vsetGoal) {
        return;
    }
    s_vsetDac     = partOf(s_subN + 1u);
    s_vsetPending = true;
    vsetTry();
}

/* One ramp step per CFG_VSET_RAMP_TICK_US. In an interrupt, because the shaping sends more than the setpoint while it
 * rises: a step late in the main loop left that boost on the DAC and OUT+ ran over the OVP window (HW-26 26.26). */
extern "C" void TIM2_IRQHandler(void) PA_IRQ;
extern "C" void TIM2_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kRamp);
    TIM2->INTFR = (uint16_t)~TIM_UIF;   /* write 0 to clear */
    const uint32_t now = micros();
    if (s_stood) {
        s_stood  = false;
        s_partUs = now - s_subUs;
    }
    if (s_subN < s_subK) {   /* else rangeTaken(): this tick is due now */
        const uint32_t late = now - s_partUs + 2u, due = late < 1000u ? late * s_subInv >> 16 : 1u, left = (uint32_t)s_subK - s_subN;
        const uint32_t n    = due == 0u ? 1u : due < left ? due : left;   /* the rest comes with the next interrupts */
        s_partUs += n * s_subUs;
        s_subN    = (uint8_t)(s_subN + n);
    } else {
        s_partUs = now;
    }
    if (s_subN < s_subK) {   /* between two ticks: the next part of the last one */
        subStep();
        return;
    }
    s_subN = 0u;
    if (const Setpoints::TickFn tick = s_tick) {
        tick();
    }
    Lock l;
    if (s_vsetWant == s_vsetTarget && s_sagNow == 0u && s_sag == 0u && s_vsetGoal == s_vsetWant && s_vsetDac == s_vsetWant && s_shape.settled(s_vsetWant)) {
        if (s_vsetPending) {
            vsetTry();
        } else if (s_tick == nullptr) {
            TIM2->CTLR1 &= (uint16_t)~TIM_CEN;   /* settled: no interrupts until the next change */
            s_stood = true;
        }
        s_ease.stop();
        s_rest = true;
        return;
    }
    uint32_t step = rampStep();
    step          = s_gentle && step > CFG_ZSWEEP_RAMP_CODES ? CFG_ZSWEEP_RAMP_CODES : step;
    if (s_vsetTarget > s_vsetWant && s_park.on) {
        s_ease.stop();
        if (s_vsetGoal == s_vsetWant && s_vsetDac == s_vsetWant && s_shape.settled(s_vsetWant) && !s_vsetPending) {
            return;
        }
    } else if (s_dip.on && dipStep()) {
        s_ease.stop();   /* down: nothing else moves the setpoint */
    } else if (s_vsetTarget > s_vsetWant) {
        step       = s_rampRate.step(step);
        step       = s_linear || s_gentle ? step : s_ease.step(step, (uint32_t)(s_vsetTarget - s_vsetWant));
        s_vsetWant = (uint16_t)(((uint32_t)(s_vsetTarget - s_vsetWant) > step) ? s_vsetWant + step : s_vsetTarget);
    } else {
        s_ease.stop();
        const uint32_t slow = s_vsetWant < CFG_FALL_LOW_CODES ? CFG_FALL_LOW_STEP : CFG_FALL_SLOW_STEP;
        step       = s_fallSlow && step > slow ? slow : step;
        s_vsetWant = (uint16_t)(((uint32_t)(s_vsetWant - s_vsetTarget) > step) ? s_vsetWant - step : s_vsetTarget);
    }
    if (s_sagNow != s_sag) {
        const int32_t d = (int32_t)s_sag - (int32_t)s_sagNow;
        s_sagNow        = (uint16_t)((int32_t)s_sagNow + (d > (int32_t)CFG_SAG_STEP ? (int32_t)CFG_SAG_STEP : d < -(int32_t)CFG_SAG_STEP ? -(int32_t)CFG_SAG_STEP : d));
    }
    const uint16_t out = s_sagNow == 0u ? s_vsetWant : s_vsetWant > s_sagNow ? (uint16_t)(s_vsetWant - s_sagNow) : (uint16_t)(s_vsetWant != 0u ? 1u : 0u);
    const bool plain = s_linear || s_gentle;
    if (plain) {
        s_shape.reset(out);
    }
    s_vsetFrom    = s_vsetGoal;
    s_vsetGoal    = plain ? out : s_shape.update(out, !OutCurrent::inLow(), CFG_VSET_RAMP_TICK_US);
    if (s_kickNow) {
        s_vsetGoal = (uint16_t)(s_vsetGoal + s_dipKick);
        s_kickNow  = false;
    }
    /* Worked out every tick, sent every 'each'-th and at the end: without the slot a DAC write pauses the ADC for 3 to 5 us and takes
     * five interrupts. */
    const bool last = s_vsetWant == s_vsetTarget && s_sagNow == s_sag && s_vsetGoal == out && s_shape.settled(out);
    const uint8_t each = s_sendEach != 0u ? s_sendEach : DacSlot::on() ? CFG_VSET_SEND_EACH : CFG_VSET_SEND_PAUSED;
    const bool parts = each == 1u && s_subK > 1u && DacSlot::on() && !s_snap;
    s_vsetDac        = parts ? partOf(1u) : s_vsetGoal;
    s_snap           = false;
    if (++s_sendN < each && !last) {
        return;
    }
    s_sendN       = 0u;
    s_vsetPending = true;
    if (s_rest && !s_gentle) {
        s_starts.put(Acq::place());
    }
    s_rest = false;
    vsetTry();
}

/* CC mode: the newest OUT+ samples decide the damping, CFG_CC_TICK_US apart. The ISET DAC is in the MCU: no pause of the ADC. */
extern "C" void TIM5_IRQHandler(void) PA_IRQ;
extern "C" void TIM5_IRQHandler(void)
{
    const PassMeter::Scope m(PassMeter::kCc);
    TIM5->INTFR = (uint16_t)~TIM_UIF;
    if (s_liftOut) {
        liftTick();
    }
    if (s_isetRamp.moving()) {   /* also while the ADC is silent: the limit has to get there */
        Lock l;
        const uint16_t at = s_isetRamp.tick();
        const int32_t  o  = (int32_t)s_isetOut + (int32_t)at - (int32_t)s_isetBase;
        s_isetBase = at;
        s_isetOut  = (uint16_t)(o < 0 ? 0 : o > (int32_t)((1u << CFG_ISET_DAC_BITS) - 1u) ? (int32_t)((1u << CFG_ISET_DAC_BITS) - 1u) : o);
        DAC_SetChannel1Data(DAC_Align_12b_R, s_isetOut);
    }
    uint32_t v;
    if (!Acq::outNewest(v)) {
        return;   /* a pause or a gap in the last samples: the term stays for this tick */
    }
    Lock l;
    const uint32_t below = s_mode ? s_mark.step(s_vsetWant) : s_vsetWant == s_vsetTarget ? s_ccBelow : s_heldBelow;
    const int32_t  t     = s_cc.step(v, s_isetBase != 0u ? below : 0u, s_ccGain, s_ccSteep, s_ccCap);
    s_ccV    = v;
    s_ccMark = below;
    int32_t c = (int32_t)s_isetBase + t;
    uint32_t i;
    bool     mid;
    uint8_t  range;
    /* OUT+ far under the setpoint, wherever a ramp has it: the limit has it already, a wake there made 12 of 20 mA [V] 26.856 */
    const uint32_t want = s_vsetWant;
    const uint32_t at   = want > CFG_CC_WAKE_ZERO ? ((want - CFG_CC_WAKE_ZERO) * CFG_CC_WAKE_OUT_Q10) >> 10 : 0u;
    if (s_isetBase == 0u || at < 2u * CFG_CC_WAKE_NEAR || v + CFG_CC_WAKE_NEAR < at) {
        s_wake.off();
    } else if (Acq::rangeRead(range) && range == 0u) {
        s_wake.low();
    } else if (Acq::ampsNewest(i, mid) && s_wake.step(v, i, mid ? s_wakeMid : s_wakeHigh, mid ? s_armMid : s_armHigh)) {
        c -= (int32_t)(CFG_CC_WAKE_MA * 1000u * CFG_CC_CODE_UA_Q16 >> 16);
        s_wakes++;
    }
    c = c < 0 ? 0 : c > (int32_t)((1u << CFG_ISET_DAC_BITS) - 1u) ? (int32_t)((1u << CFG_ISET_DAC_BITS) - 1u) : c;
    if ((uint16_t)c != s_isetOut) {
        s_isetOut = (uint16_t)c;
        DAC_SetChannel1Data(DAC_Align_12b_R, (uint16_t)c);
    }
}

/* Every current reading. In CC the unit's own calibrated reading corrects the limit: a mean of CFG_CC_TRIM_WIN_US, one step. */
void Setpoints::ccSample(uint32_t ua)
{
    uint32_t   mv;
    const bool in = s_ccTrimOn && s_isetCal && s_cc.ticks() >= CFG_CC_TRIM_WAIT_TICKS && Ovp::outMv(mv, CFG_RAMP_OUT_MAX_MS) &&
                    mv >= CFG_CC_TRIM_MIN_MV;
    uint32_t limit, step;
    {
        Lock l;   /* a sequence step changes both in the ramp interrupt */
        limit = s_capMa < s_setMa ? s_capMa * 1000u : s_setUa;
        step  = s_limitN;
    }
    if (s_ccTrim.sample(micros(), ua, limit, step, in)) {
        isetApply();
    }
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
    static_assert(CFG_VSET_RAMP_TICK_US % CFG_VSET_SUB == 0u, "whole counts a part");
    TIM2->ATRLR     = CFG_VSET_RAMP_TICK_US / CFG_VSET_SUB * (CFG_VSET_TIM_HZ / 1000000u) - 1u;
    TIM2->SWEVGR    = TIM_UG;    /* loads PSC */
    TIM2->INTFR     = (uint16_t)~TIM_UIF;
    TIM2->DMAINTENR = TIM_UIE;
    NVIC_EnableIRQ(TIM2_IRQn);

    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM5, ENABLE);
    TIM5->CTLR1     = TIM_URS;
    TIM5->PSC       = (uint16_t)(CFG_HCLK_HZ / CFG_VSET_TIM_HZ - 1u);
    TIM5->ATRLR     = CFG_CC_TICK_US * (CFG_VSET_TIM_HZ / 1000000u) - 1u;
    TIM5->SWEVGR    = TIM_UG;
    TIM5->INTFR     = (uint16_t)~TIM_UIF;
    TIM5->DMAINTENR = TIM_UIE;
    NVIC_EnableIRQ(TIM5_IRQn);
    TIM5->CTLR1    |= TIM_CEN;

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
    if (DAC_GetDataOutputValue(DAC_Channel_1) != s_isetOut) {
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
