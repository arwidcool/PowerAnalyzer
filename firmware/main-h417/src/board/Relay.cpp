#include "board/Relay.h"
#include "system/Fmt.h"

#include <string.h>

#include "board/Ads1115.h"
#include "board/ChargePump.h"
#include "board/LetDown.h"
#include "board/Ovp.h"
#include "board/PumpMon.h"
#include "board/StreamCorr.h"
#include "board/Acq.h"
#include "board/SelfTest.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_age.h"

namespace {

bool s_closed;
LetDown s_let;

enum class Dis : uint8_t { Idle, Settle, On, Release };

Dis         s_dis;
uint32_t    s_disMs;        /* entry of the current state */
uint32_t    s_onMs;         /* RLY_FET on */
bool        s_scanBusy;
bool        s_haveSense;
int32_t     s_senseMv;      /* last SENSE+ reading during this pulse */
const char *s_why;          /* why this pulse ended */
uint32_t    s_pulseMs;
uint32_t    s_runs;
bool        s_auto;         /* setting: discharge on every EN_COS fall */
bool        s_prevCos;
StreamCorr::RelayLog s_log;

void note(uint16_t bit, bool on)   /* a protection opens K1 in its interrupt */
{
    uint32_t irq;
    __asm volatile("csrr %0, 0x800" : "=r"(irq));
    __disable_irq();
    s_log.put(Acq::place(), millis(), bit, on);
    __asm volatile("csrw 0x800, %0" : : "r"(irq));
}
bool        s_tail;      /* output off, the pump still on */
uint32_t    s_tailMs;
bool        s_autoPend;     /* EN_COS fell: waiting for the interlocks to allow the discharge */
uint32_t    s_autoMs;
uint32_t    s_maxMs = CFG_DISCHARGE_MAX_MS;   /* OUTP:DISC:TIME */

constexpr uint32_t kAdsMaxUv = CFG_ADS_FSR_UV(0u);   /* the largest ADS1115 full scale: bound for include/fixmath.h */

/* SENSE+ in mV from the ADS1115 AIN0 reading (SENSE+ / 8). */
int32_t senseMv() { return Fix::mulDivS<1000u, CFG_DIV_OUT_PPM, kAdsMaxUv>(Ads1115::uv(0u)); }

void startRelease(const char *why)
{
    digitalWrite(PIN_RLY_FET, LOW);   /* FET first */
    s_pulseMs = s_dis == Dis::On ? millis() - s_onMs : 0u;
    s_why     = why;
    s_dis     = Dis::Release;
    s_disMs   = millis();
}

PA_COLD void onSense(bool ok, void *)
{
    s_scanBusy = false;
    if (!ok || s_dis != Dis::On) {
        return;
    }
    s_senseMv   = senseMv();
    s_haveSense = true;
    if (s_senseMv < (int32_t)CFG_DISCHARGE_STOP_MV && millis() - s_onMs >= CFG_DISCHARGE_MIN_MS) {
        startRelease("below 0.5 V");
    }
}

void drive(uint8_t pin, bool high)
{
    digitalWrite(pin, high ? HIGH : LOW);   /* output register first: no glitch */
    pinMode(pin, OUTPUT);
    digitalWrite(pin, high ? HIGH : LOW);
}

PA_COLD void cmdK1(uint8_t argc, char **argv)
{
    char a[12], b[12];
    if (argc >= 2 && Relay::discharging()) {
        Debug::print("  refused: discharge on: 'dis 0' first\r\n");
        return;
    }
    if (argc >= 2) {
        if (strcmp(argv[1], "1") == 0) {
            const char *why = Relay::closeK1();
            if (why) {
                Debug::printf("  refused: %s\r\n", why);
                return;
            }
        } else if (strcmp(argv[1], "0") == 0) {
            Relay::openK1();
        } else {
            Debug::print("  usage: k1 [0|1]\r\n");
            return;
        }
    }
    uint32_t out;
    const bool have = Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS);
    Debug::printf("  K1 %s (RELAY_CTRL %s), discharge %s, setpoint %s V", s_closed ? "closed" : "open",
                  digitalRead(PIN_RELAY_CTRL) ? "high" : "low", Relay::discharging() ? "on" : "off",
                  Debug::fixed(a, sizeof(a), (int32_t)Ovp::targetMv(), 3));
    if (have) {
        Debug::printf(", OUT+ %s V", Debug::fixed(b, sizeof(b), (int32_t)out, 3));
    }
    Debug::print("\r\n");
}

PA_COLD void cmdDis(uint8_t argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "auto") == 0) {
        if (argc < 3 || (strcmp(argv[2], "1") != 0 && strcmp(argv[2], "0") != 0)) {
            Debug::print("  usage: dis auto 1|0\r\n");
            return;
        }
        Relay::setAutoDischarge(argv[2][0] == '1');
    } else if (argc >= 2) {
        if (strcmp(argv[1], "1") == 0) {
            if (const char *why = Relay::dischargeOn()) {
                Debug::printf("  refused: %s\r\n", why);
                return;
            }
            Debug::printf("  discharge on: RLY1, FET in %lu ms, stop below 0.5 V after %lu s, at most %lu s\r\n",
                          (unsigned long)CFG_DISCHARGE_RLY1_MS, (unsigned long)(CFG_DISCHARGE_MIN_MS / 1000u),
                          (unsigned long)(s_maxMs / 1000u));
            return;
        }
        if (strcmp(argv[1], "0") == 0) {
            Relay::dischargeOff();
        } else {
            Debug::print("  usage: dis [0|1|auto 1|0]\r\n");
            return;
        }
    }
    static const char *const kName[4] = {"off", "RLY1 settling", "on", "going off"};
    char                     a[12];
    Debug::printf("  discharge %s, auto %s (RELAY_CTRL_FET %s, RLY_FET %s)", kName[(unsigned)s_dis], s_auto ? "on" : "off",
                  digitalRead(PIN_RELAY_CTRL_FET) ? "high" : "low", digitalRead(PIN_RLY_FET) ? "high" : "low");
    if (s_dis == Dis::On && s_haveSense) {
        Debug::printf(", SENSE+ %s V", Debug::fixed(a, sizeof(a), s_senseMv, 3));
    }
    if (s_runs != 0u) {
        Debug::printf(", last: %s, %lu ms", s_why, (unsigned long)s_pulseMs);
    }
    Debug::print("\r\n");
}

}  // namespace

PA_COLD const char *Relay::dischargeOn()
{
    if (s_dis != Dis::Idle) {
        return s_dis == Dis::Release ? "going off: wait" : nullptr;   /* already on is not an error */
    }
    if (SourceEnable::cosOn() || SelfTest::running()) {
        return "LDO on: 'en cos 0' first";
    }
    if (!Setpoints::vsetAtZero()) {
        return "VSET not 0: 'vout 0' first";
    }
    if (s_closed && !s_let.on) {   /* let down: K1 stays closed, so OUT+ shows the posts while they are discharged (owner 12-29) */
        return "K1 closed: 'k1 0' first";
    }
    s_haveSense = false;
    s_scanBusy  = false;
    digitalWrite(PIN_RELAY_CTRL_FET, HIGH);   /* RLY1 coil */
    note(StreamCorr::RelayLog::kDis, true);
    s_dis   = Dis::Settle;
    s_disMs = millis();
    s_let.maxMs = CFG_LETDOWN_DIS_MS;
    s_runs++;
    return nullptr;
}

void Relay::dischargeOff()
{
    if (s_dis == Dis::Settle || s_dis == Dis::On) {
        startRelease("stopped");
    }
}

bool Relay::discharging() { return s_dis != Dis::Idle; }
int32_t Relay::dischargeMv() { return s_dis != Dis::Idle && s_haveSense ? s_senseMv : 0; }

void Relay::setAutoDischarge(bool on)
{
    s_auto = on;
    if (!on) {
        s_autoPend = false;
    }
}

bool Relay::autoDischarge() { return s_auto; }

PA_COLD void Relay::setDischargeMs(uint32_t ms) { s_maxMs = ms > CFG_DISCHARGE_MAX_MS ? CFG_DISCHARGE_MAX_MS : ms; }
uint32_t Relay::dischargeMs() { return s_maxMs; }

void Relay::openK1()
{
    s_let.on = false;
    digitalWrite(PIN_RELAY_CTRL, LOW);
    s_closed = false;
    note(StreamCorr::RelayLog::kOut, false);
}

uint16_t Relay::streamWord(uint32_t first) { return s_log.word(first, millis()); }

PA_COLD const char *Relay::closeK1()
{
    if (discharging()) {
        return "discharge on: 'dis 0' first";
    }
    if (!SourceEnable::cosOn()) {
        return "LDO off: 'en cos 1' first";
    }
    if (SelfTest::running() || !SelfTest::passed()) {
        return "self-test not passed";
    }
    uint32_t out;
    if (!Ovp::outMv(out, CFG_RELAY_SAMPLE_MAX_MS)) {
        return "no fresh OUT+ reading";
    }
    const uint32_t tgt  = Ovp::targetMv();
    const uint32_t diff = out > tgt ? out - tgt : tgt - out;
    if (diff > CFG_RELAY_WINDOW_MV) {
        return "OUT+ not at the setpoint yet";
    }
    if (SelfTest::postsMv() == UINT32_MAX) {
        return "posts not read yet, try again";
    }
    if (SelfTest::postsMv() > tgt + CFG_OVP_MARGIN_MV) {   /* S11: the charge would go into the board through K1 */
        return "posts charged above the setpoint: 'vout' up to it, or 'en cos 0' and 'dis 1'";
    }
    /* F28 12-15: K1 closed with the pump off left the range FETs off at 1 A (TEST-PLAN hazard 1). */
    uint32_t pmv;
    bool     sat;
    if (!ChargePump::pumpOn()) {
        return "charge pump off: 'pump 1' first";
    }
    if (!PumpMon::mv(pmv, sat, CFG_PUMP_VMON_MAX_AGE_MS) || (!sat && pmv < out + CFG_PUMP_K1_MIN_MV)) {
        return "charge pump not up yet";
    }
    digitalWrite(PIN_RELAY_CTRL, HIGH);
    s_closed = true;
    note(StreamCorr::RelayLog::kOut, true);
    return nullptr;
}

bool Relay::k1Closed() { return s_closed; }
bool Relay::holding() { return s_let.on; }

PA_COLD void Relay::letDown()
{
    uint32_t mv;
    if (s_closed && Ovp::outMv(mv, CFG_RELAY_SAMPLE_MAX_MS)) {
        s_let.start(millis(), mv, s_auto ? CFG_LETDOWN_DIS_MS : CFG_LETDOWN_MAX_MS);
    } else {
        openK1();
    }
}

/* Every pass while K1 waits for OUT+ */
PA_COLD_SEC static void letStep(uint32_t now)
{
    uint32_t   mv    = 0u;
    const bool fresh = Ovp::outMv(mv, CFG_RELAY_SAMPLE_MAX_MS);
    if (s_let.done(now, mv, fresh)) {
        Debug::printf("\r\n  K1 open: %lu mV, %lu ms after the switch-off\r\n", (unsigned long)mv, (unsigned long)(now - s_let.startMs));
        Relay::openK1();
    }
}
bool Relay::offTail() { return s_tail; }

PA_COLD static void autoStart(uint32_t now)
{
    if (const char *why = Relay::dischargeOn()) {
        if (now - s_autoMs >= CFG_DISCHARGE_AUTO_WAIT_MS) {
            s_autoPend = false;
            Debug::printf("\r\n  auto discharge skipped: %s\r\n", why);
        }
    } else {
        s_autoPend = false;
        Debug::print("\r\n  auto discharge on\r\n");
    }
}

/* While a discharge runs, steps of ms */
PA_COLD static void disStep(uint32_t now)
{
    if (s_dis != Dis::Release && (SourceEnable::cosOn() || !Setpoints::vsetAtZero())) {
        startRelease("interlock");   /* backstop: EN_COS or VSET came up with the path on */
        Debug::print("\r\n  discharge off: LDO or VSET changed\r\n");
    }
    switch (s_dis) {
    case Dis::Settle:
        if (msSince(s_disMs) >= CFG_DISCHARGE_RLY1_MS) {
            digitalWrite(PIN_RLY_FET, HIGH);
            s_dis   = Dis::On;
            s_onMs  = now;
            s_disMs = now;
        }
        break;
    case Dis::On:
        if (msSince(s_onMs) >= s_maxMs) {
            startRelease("time-out");
            Fault::raise(FAULT_DISCHARGE, (uint16_t)(s_haveSense && s_senseMv > 0 ? s_senseMv : 0),
                         faultRuntimeSeverity(FAULT_DISCHARGE));
        } else if (!s_scanBusy && Ads1115::up() && !Ads1115::busy()) {
            s_scanBusy = Ads1115::scan(0x01u, onSense, nullptr);   /* SENSE+ only */
        }
        break;
    case Dis::Release:
        if (msSince(s_disMs) >= CFG_DISCHARGE_FET_OFF_MS) {
            digitalWrite(PIN_RELAY_CTRL_FET, LOW);   /* RLY1 after the FET */
            note(StreamCorr::RelayLog::kDis, false);
            s_dis = Dis::Idle;
            char a[12];
            Debug::printf("\r\n  discharge off: %s, %lu ms", s_why, (unsigned long)s_pulseMs);
            if (s_haveSense) {
                Debug::printf(", SENSE+ %s V", Debug::fixed(a, sizeof(a), s_senseMv, 3));
            }
            Debug::print("\r\n");
        }
        break;
    default:
        break;
    }
}

void Relay::task()
{
    const uint32_t now = millis();
    if (s_closed && !SourceEnable::cosOn()) {
        if (s_let.on) {
            letStep(now);
        } else {
            openK1();
            Debug::print("\r\n  K1 open: LDO off\r\n");
        }
    }
    const bool     cos = SourceEnable::cosOn();
    if (s_prevCos && !cos) {
        s_tail   = true;
        s_tailMs = now;
        /* F28 28.32: output off is the safe state, the range FETs need no gate drive with K1 open: off after the tail */
        if (s_auto) {
            s_autoPend = true;     /* the hook: EN_COS fell, whatever the cause */
            s_autoMs   = now;
        }
    }
    s_prevCos = cos;
    if (cos) {
        s_tail = false;
    } else if (s_tail && !s_closed && now - s_tailMs >= CFG_OFF_TAIL_MS) {
        s_tail = false;
        if (!ChargePump::testMode() && !SelfTest::running()) ChargePump::pump(false);   /* a start under way has it */
    }
    if (cos) {
        s_autoPend = false;
    }
    if (s_autoPend && !cos && !Setpoints::vsetAtZero()) {
        Setpoints::vsetNow0();     /* F28 28.32: output off at a setpoint; EN_COS is low, so VSET 0 is safe and 'en cos 1' wants it anyway */
    }
    if (s_autoPend && s_dis == Dis::Idle) {
        autoStart(now);
    }
    if (s_dis == Dis::Idle) {
        return;
    }
    disStep(now);
}

void Relay::safe()
{
    drive(PIN_RELAY_CTRL, false);
    drive(PIN_RELAY_CTRL_FET, false);
    drive(PIN_RLY_FET, false);
    s_closed = false;
    s_let.on = false;
    s_dis    = Dis::Idle;
    s_autoPend = false;
}

PA_COLD Ladder::Status Relay::begin()
{
    safe();
    return Ladder::OK;
}

PA_COLD Ladder::Status Relay::verify(char *detail, size_t n)
{
    const uint8_t pins[3]  = {PIN_RELAY_CTRL, PIN_RELAY_CTRL_FET, PIN_RLY_FET};
    const char   *names[3] = {"RELAY_CTRL", "RELAY_CTRL_FET", "RLY_FET"};
    for (uint8_t i = 0; i < 3u; i++) {
        if (pinModeRead(pins[i]) != OUTPUT) {
            Fmt::format(detail, n, "%s not driven", names[i]);
            return Ladder::FAIL;
        }
    }
    if ((digitalRead(PIN_RELAY_CTRL) != 0) != s_closed) {
        Fmt::format(detail, n, "RELAY_CTRL level does not match K1 state");
        return Ladder::FAIL;
    }
    const bool coil = s_dis != Dis::Idle, fet = s_dis == Dis::On;   /* at boot Idle: both must be low */
    if ((digitalRead(PIN_RELAY_CTRL_FET) != 0) != coil || (digitalRead(PIN_RLY_FET) != 0) != fet) {
        Fmt::format(detail, n, "discharge path level does not match its state");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "K1 %s, discharge %s", s_closed ? "closed" : "open", s_dis == Dis::Idle ? "off" : "on");
    return Ladder::OK;
}

PA_COLD_DATA const Console::Cmd Relay::cmds[] = {
    {"k1", "k1 [0|1]: output relay, OUT+ to the posts", cmdK1},
    {"dis", "dis [0|1|auto 1|0]: discharge the posts through 94 R", cmdDis},
};
const uint8_t Relay::kCmdCount = (uint8_t)(sizeof(Relay::cmds) / sizeof(Relay::cmds[0]));
