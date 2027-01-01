#include "board/SelfTest.h"
#include "system/Fmt.h"

#include <string.h>

#include "board/Ads1115.h"
#include "board/OutputSeq.h"
#include "board/Ovp.h"
#include "board/ProtectLogic.h"
#include "board/PumpMon.h"
#include "board/Relay.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

constexpr uint32_t kAdsMaxUv = CFG_ADS_FSR_UV(0u);   /* the largest ADS1115 full scale: bound for include/fixmath.h */

enum class Kind : uint8_t { None, Command, EnableA, EnableB, Periodic, Posts };   /* Posts: SENSE+ only, cal switch open */
enum class St : uint8_t { Idle, Settle, Scan };

Kind     s_kind = Kind::None;
St       s_st   = St::Idle;
bool     s_calOn;
bool     s_calUser;        /* the console's cal state, put back after a run */
uint32_t s_calMs;          /* millis() of the last cal switch change */
uint32_t s_enMs;           /* millis() when phase B turned EN_COS on */
uint32_t s_goodMs;         /* the pump last said the OUT+ buffer is right */
uint32_t s_t0;             /* run start, for the time-out */
uint32_t s_lastMs;         /* end of the last run */
bool     s_scanDone;
bool     s_scanOk;
bool     s_passed;
bool     s_lastPass;
uint32_t s_postsMv = UINT32_MAX;   /* SENSE+ at the last reading with K1 open, UINT32_MAX = none since K1 opened */
uint32_t s_scanMv;                 /* OUT+ when the scan began */
uint8_t  s_looks;                  /* failed looks in this run */
bool     s_open;                   /* K1 closed: this look is with the cal switch open, for the drop of the sense leads */
constexpr uint32_t kMaxDropUv = (uint32_t)((uint64_t)CFG_SENSE_MAX_DROP_MV * CFG_DIV_OUT_PPM / 1000u);   /* at the tap */
uint32_t s_runs;
uint32_t s_fails;
uint32_t s_scanRun;                /* the run a scan belongs to */

/* OUTP ON as the zero sweep began ended its run with the scan still going. The answer came in the next run and was taken for that
 * one's: 0.05 V now against the 5.00 V of the last output, fault 34 on a good board [V] 26.1484. */
void scanDone(bool ok, void *run)
{
    if ((uint32_t)(uintptr_t)run != s_scanRun) {
        return;
    }
    s_scanOk   = ok;
    s_scanDone = true;
}

PA_COLD void start(Kind k)
{
    s_calUser  = s_calOn;
    s_looks    = 0u;
    s_open     = (k == Kind::Periodic || k == Kind::Command) && Relay::k1Closed() && !s_calOn;
    s_scanRun++;
    if ((k == Kind::Periodic || k == Kind::Command) && Relay::k1Closed() && !s_open) {
        SelfTest::cal(true);
    }
    s_kind     = k;
    s_st       = St::Settle;
    s_t0       = millis();
    s_scanDone = false;
}

/* One more look in the same run, with the cal switch open or closed */
PA_COLD void look(bool open)
{
    s_open = open;
    SelfTest::cal(!open);
    s_st       = St::Settle;
    s_t0       = millis();
    s_scanDone = false;
}

/* One more look with the cal switch as it is */
PA_COLD void again()
{
    s_st       = St::Settle;
    s_t0       = millis();
    s_scanDone = false;
}

PA_COLD ProtectLogic::PumpLook pump()
{
    uint32_t   mv = 0u;
    bool       sat = false;
    const bool have = PumpMon::mv(mv, sat, CFG_PUMP_VMON_MAX_AGE_MS);
    const auto l = ProtectLogic::pumpLook(have, sat, mv, PumpMon::outThen());
    if (l == ProtectLogic::PumpLook::Good) {
        s_goodMs = millis();
    }
    return l;
}

void end()
{
    SelfTest::cal(s_calUser);
    s_st     = St::Idle;
    s_kind   = Kind::None;
    s_lastMs = millis();
}

char *volts(char *b, size_t n, int32_t uvAtTap)   /* the tap reading as volts at OUT+ / SENSE+ */
{
    return Debug::fixed(b, n, Fix::mulDivS<1000u, CFG_DIV_OUT_PPM, kAdsMaxUv>(uvAtTap), 3);
}

/* EN_COS low, VSET 0, K1 open: a buffer failure with the LDO on */
void shutDown(int32_t a, int32_t b, uint16_t diffMv)
{
    SourceEnable::cos(false);
    Setpoints::vsetNow0();
    Ovp::openK1();
    s_passed = false;
    Fault::raise(FAULT_SELFTEST, diffMv, faultRuntimeSeverity(FAULT_SELFTEST));
    char x[16], y[16];
    Debug::printf("\r\n  SELF-TEST FAIL: SENSE+ %s V, OUT+ %s V. EN_COS low, K1 open, VSET 0\r\n",
                  volts(x, sizeof(x), a), volts(y, sizeof(y), b));
}

/* Relay open. SENSE+ has whatever the device holds, so it says nothing of the OUT+ buffer: with leads on a device at 0.2 V every
 * start was refused [V] 12-29. The pump tells, once the LDO is on */
PA_COLD void byPump(bool ok, int32_t a, int32_t b)
{
    if (s_kind == Kind::EnableA) {
        if (!ok) {
            s_runs++;
            s_fails++;
            s_lastPass = false;
            Fault::raise(FAULT_SELFTEST, 0u, faultRuntimeSeverity(FAULT_SELFTEST));
            Debug::printf("  refused: ADS1115 read failed, LDO stays off\r\n");
        } else if (const char *why = SourceEnable::cosApply()) {
            Debug::printf("  refused: %s\r\n", why);
        } else {
            Debug::printf("  LDO on at VSET 0, checking the OUT+ buffer\r\n");
            s_kind = Kind::EnableB;
            s_enMs = s_goodMs = millis();
            again();
            return;
        }
        end();
        return;
    }
    const bool on = SourceEnable::cosOn();
    const auto l  = pump();
    if (on && ok && l != ProtectLogic::PumpLook::Good && s_kind == Kind::EnableB && millis() - s_goodMs < CFG_SELFTEST_PUMP_MS) {
        again();
        return;
    }
    const bool pass = ok && (!on || l == ProtectLogic::PumpLook::Good);
    s_runs++;
    s_fails += pass ? 0u : 1u;
    s_lastPass = pass;
    Debug::printf("\r\n  self-test %s%s\r\n", pass ? "PASS" : "FAIL", on ? ", LDO on" : ", LDO off: OUT+ not checked");
    if (!pass && on) {
        shutDown(a, b, 0u);
    } else if (on) {
        s_passed = true;
    }
    end();
}

/* once per self-test */
PA_COLD void evaluate(bool ok)
{
    const int32_t  a    = Ads1115::uv(0);   /* SENSE_DIV */
    const bool     open = !Relay::k1Closed();
    if (ok && open) {
        s_postsMv = a > 0 ? Fix::mulDiv<1000u, CFG_DIV_OUT_PPM, kAdsMaxUv>((uint32_t)a) : 0u;
    }
    if (s_kind == Kind::Posts) {
        (void)pump();   /* looked at with the relay open too: a start of 3 s and a fall just before the next test were fault 34 on a good board */
        end();
        return;
    }
    if (s_kind == Kind::EnableA || s_kind == Kind::EnableB || (s_kind == Kind::Command && open)) {
        byPump(ok, a, Ads1115::uv(1));
        return;
    }
    if (s_open && open) {
        end();   /* K1 opened meanwhile: the posts are read next */
        return;
    }
    const int32_t  b    = Ads1115::uv(1);   /* OUT_DIV */
    const uint32_t aa   = (uint32_t)(a < 0 ? -a : a);
    const uint32_t bb   = (uint32_t)(b < 0 ? -b : b);
    const uint32_t d    = (uint32_t)(a > b ? a - b : b - a);
    const uint32_t m    = aa > bb ? aa : bb;
    const uint32_t tol  = Fix::mulDiv<CFG_SELFTEST_TOL_PPM, 1000000u, kAdsMaxUv>(m);
    const uint32_t lim  = ProtectLogic::selfTestLimitUv(aa, tol, open);
    const ProtectLogic::LeadLook leads = ProtectLogic::leadLook(a, b, lim, kMaxDropUv);
    if (ok && s_open && leads == ProtectLogic::LeadLook::Near) {
        look(false);   /* no leads, or no drop on them: only the closed switch tells */
        return;
    }
    bool pass = ok && (d <= lim || (s_open && leads == ProtectLogic::LeadLook::Drop));
    if (pass && pump() == ProtectLogic::PumpLook::High) {   /* without leads SENSE+ follows the buffer, dead or not */
        if (millis() - s_goodMs < CFG_SELFTEST_PUMP_MS + CFG_SELFTEST_PERIOD_MS) {
            end();
            s_lastMs = millis() - (CFG_SELFTEST_PERIOD_MS - CFG_SELFTEST_MOVED_MS);   /* after a fall it takes a while */
            return;
        }
        pass = false;
    }
    const uint32_t dMv  = Fix::mulDiv<1000u, CFG_DIV_OUT_PPM, 2u * kAdsMaxUv>(d);
    const uint16_t arg  = (uint16_t)(dMv > 65535u ? 65535u : dMv);
    if (ok && !pass && SourceEnable::cosOn() && (s_kind == Kind::Periodic || s_kind == Kind::Command)) {
        /* the two readings are taken one after the other: a voltage step between them is no fault [V] 26.128 */
        uint32_t   mv    = s_scanMv;
        const bool fresh = Ovp::outMv(mv, CFG_RELAY_SAMPLE_MAX_MS);
        if (fresh && (mv > s_scanMv ? mv - s_scanMv : s_scanMv - mv) > CFG_SELFTEST_MOVE_MV) {
            if (s_kind == Kind::Command) {
                Debug::printf("  selftest: OUT+ is moving, again in a moment\r\n");
            }
            end();
            s_lastMs = millis() - (CFG_SELFTEST_PERIOD_MS - CFG_SELFTEST_MOVED_MS);
            return;
        }
        /* SENSE+ under OUT+: a load that stepped up since the open look shows its lead drop now, so from the open look again */
        const bool under = b > a && !open && !s_calUser;
        if (++s_looks < (under ? CFG_SELFTEST_LOOKS_UNDER : CFG_SELFTEST_LOOKS)) {
            look(under || s_open);
            return;
        }
    }
    s_runs++;
    s_lastPass = pass;
    if (!pass) {
        s_fails++;
    }

    if (s_kind == Kind::Command) {
        char x[16], y[16], z[16], w[16];
        if (!ok) {
            Debug::printf("  selftest FAIL: ADS1115 read failed\r\n");
        } else {
            Debug::printf("  selftest %s  SENSE+ %s V  OUT+ %s V  diff %s V  limit %s V\r\n", pass ? "PASS" : "FAIL",
                          volts(x, sizeof(x), a), volts(y, sizeof(y), b), volts(z, sizeof(z), (int32_t)d),
                          volts(w, sizeof(w), (int32_t)lim));
        }
    }

    switch (s_kind) {
    case Kind::Periodic:
        if (pass) {
            s_passed = true;
        } else {
            shutDown(a, b, arg);
        }
        break;
    case Kind::Command:
        if (pass) {
            s_passed = s_passed || SourceEnable::cosOn();
        } else if (SourceEnable::cosOn()) {
            shutDown(a, b, arg);
        } else {
            Fault::raise(FAULT_SELFTEST, arg, faultRuntimeSeverity(FAULT_SELFTEST));
        }
        break;
    default:
        break;
    }
    end();
}

PA_COLD void cmdCal(uint8_t argc, char **argv)
{
    if (argc >= 2) {
        const bool v1 = strcmp(argv[1], "1") == 0;
        if (!v1 && strcmp(argv[1], "0") != 0) {
            Debug::printf("  cal [0|1]\r\n");
            return;
        }
        if (s_st != St::Idle) {
            Debug::printf("  self-test running, try again\r\n");
            return;
        }
        SelfTest::cal(v1);
        s_calUser = v1;
    }
    Debug::printf("  CAL_VOLT_MOS %s\r\n", s_calOn ? "high (OUT+ to SENSE+ closed)" : "low (open)");
}

PA_COLD void cmdSelftest(uint8_t, char **)
{
    if (s_st != St::Idle) {
        Debug::printf("  self-test running, try again\r\n");
        return;
    }
    if (!Ads1115::up()) {
        Debug::printf("  ADS1115 down: 'check' for why\r\n");
        return;
    }
    start(Kind::Command);
}

}  // namespace

void SelfTest::cal(bool on)
{
    digitalWrite(PIN_CAL_VOLT_MOS, on ? HIGH : LOW);
    if (on != s_calOn) {
        s_calMs = millis();
    }
    s_calOn = on;
}

bool SelfTest::calOn() { return s_calOn; }
bool SelfTest::running() { return s_st != St::Idle && s_kind != Kind::Posts; }
bool SelfTest::passed() { return s_passed; }
uint32_t SelfTest::postsMv() { return s_postsMv; }
void     SelfTest::postsForget() { s_postsMv = UINT32_MAX; }

PA_COLD const char *SelfTest::requestEnable()
{
    if (s_st != St::Idle) return "self-test running, try again";
    if (!Ads1115::up()) return "ADS1115 down: no self-test";
    if (!Ovp::ready()) return "TPC51701 down: no OVP";
    uint32_t mv;
    if (!Ovp::outMv(mv, CFG_RELAY_SAMPLE_MAX_MS)) return "no fresh OUT+ reading";
    if (mv > CFG_OVP_MARGIN_MV) return "OUT+ not at 0 with the LDO off: wait, or 'calsw 0'";   /* else a shorted pass element */
    start(Kind::EnableA);
    return nullptr;
}

void SelfTest::cancelEnable()
{
    if (s_kind == Kind::EnableA) {
        end();
    }
}

/* A test runs: at output on, then every CFG_SELFTEST_PERIOD_MS */
PA_COLD static void testStep(uint32_t now)
{
    if ((s_kind == Kind::EnableB || s_kind == Kind::Periodic || s_kind == Kind::Posts) &&
        !SourceEnable::cosOn()) {
        end();   /* LDO turned off meanwhile: nothing left to guard */
        return;
    }
    if (s_st == St::Settle) {
        const bool settled = (uint32_t)(now - s_calMs) >= CFG_ADS_SETTLE_MS &&
                             (s_kind != Kind::EnableB || (uint32_t)(now - s_enMs) >= CFG_ADS_SETTLE_MS);
        if (settled && Ads1115::scan(s_kind == Kind::Posts ? 0x01u : 0x03u, scanDone, (void *)(uintptr_t)s_scanRun)) {
            s_st = St::Scan;
            s_scanMv = 0u;
            Ovp::outMv(s_scanMv, CFG_RELAY_SAMPLE_MAX_MS);
        } else if ((uint32_t)(now - s_t0) > CFG_SELFTEST_TIMEOUT_MS) {
            evaluate(false);   /* ADS1115 never free */
        }
        return;
    }
    if (s_scanDone) {
        s_scanDone = false;
        evaluate(s_scanOk);
    }
}

void SelfTest::task()
{
    const uint32_t now = millis();
    if (Relay::k1Closed()) {
        s_postsMv = UINT32_MAX;
    }
    if (s_st == St::Idle) {
        /* K1 open: the cal switch would tie charged posts to OUT+, so only read them */
        const bool posts = !Relay::k1Closed() && !s_calOn;
        if (SourceEnable::cosOn() && Ads1115::up() &&
            ((posts && s_postsMv == UINT32_MAX) || (uint32_t)(now - s_lastMs) >= (posts ? (OutputSeq::state() == OutputSeq::St::Ramp ? CFG_OUTSEQ_POSTS_MS : CFG_SELFTEST_POSTS_MS) : CFG_SELFTEST_PERIOD_MS))) {
            start(posts ? Kind::Posts : Kind::Periodic);
        }
        if (!SourceEnable::cosOn()) {
            s_passed = false;
        }
        return;
    }
    testStep(now);
}

void SelfTest::safe()
{
    s_st   = St::Idle;
    s_kind = Kind::None;
    cal(false);
    s_calUser = false;
}

PA_COLD Ladder::Status SelfTest::begin()
{
    digitalWrite(PIN_CAL_VOLT_MOS, LOW);   /* photo-MOS open: remote sense is not shorted */
    pinMode(PIN_CAL_VOLT_MOS, OUTPUT);
    s_calOn = false;
    s_calMs = millis();
    s_lastMs = millis();
    return Ladder::OK;
}

PA_COLD Ladder::Status SelfTest::verify(char *detail, size_t n)
{
    if (pinModeRead(PIN_CAL_VOLT_MOS) != OUTPUT || (digitalRead(PIN_CAL_VOLT_MOS) != 0) != s_calOn) {
        Fmt::format(detail, n, "CAL_VOLT_MOS not driven %s", s_calOn ? "high" : "low");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "CAL_VOLT_MOS %s, %lu runs %lu fails%s", s_calOn ? "high" : "low", (unsigned long)s_runs,
             (unsigned long)s_fails, s_runs ? (s_lastPass ? ", last PASS" : ", last FAIL") : "");
    return (s_runs && !s_lastPass) ? Ladder::WARN : Ladder::OK;
}

PA_COLD_DATA const Console::Cmd SelfTest::cmds[] = {
    {"calsw", "calsw [0|1]: photo-MOS across OUT+ and SENSE+", cmdCal},
    {"selftest", "selftest", cmdSelftest},
};
const uint8_t SelfTest::kCmdCount = (uint8_t)(sizeof(SelfTest::cmds) / sizeof(SelfTest::cmds[0]));
