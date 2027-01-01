#include "board/Protect.h"

#include "board/Adc51701.h"
#include "board/Acq.h"
#include "board/CapModel.h"
#include "board/ChargePump.h"
#include "board/LimitMode.h"
#include "board/Ovp.h"
#include "board/ProtectLogic.h"
#include "board/PumpMon.h"
#include "board/RailMon.h"
#include "board/Relay.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board/UsbPd.h"
#include "board/Watchdog.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"

#include "fixmath.h"
#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_age.h"

namespace {

bool                  s_foldOn = true;
ProtectLogic::FoldTrip s_fold;
uint32_t              s_foldTrips;
uint32_t              s_foldSamples;
uint32_t              s_foldLastUs;
uint32_t              s_foldMaxGapUs;
uint32_t              s_foldLastMa;
ProtectLogic::Mean<CFG_ILIM_AVG_SHIFT> s_foldMean;
uint32_t              s_foldMeanUs;

ProtectLogic::PowerLimit s_power;
uint32_t              s_powerMw = CFG_LDO_P_MAX_MW;
uint32_t              s_powerHits;
uint32_t              s_overMa = CFG_ISET_MAX_MA;   /* CURR:PROT */
uint32_t              s_overUs = CFG_OCP_DELAY_US;
uint32_t              s_overAt;     /* over it since */
bool                  s_overOn;

ProtectLogic::SupplyLow s_low;
ProtectLogic::HeldFor   s_okLow;
ProtectLogic::HeldFor   s_pgLow;
ProtectLogic::VpreHigh  s_vpreHigh;
ProtectLogic::HeldFor   s_pumpLow;
ProtectLogic::HeldFor   s_railLow;
bool                    s_pgSeen;
bool                    s_latched;
bool                    s_reqOpen;
uint32_t                s_reqMs;
bool                    s_haveVin;
uint32_t                s_vinMv;
uint32_t                s_vinMs;
uint32_t                s_supplyTrips;
bool                    s_hseLost;

void safeOrder()
{
    Relay::openK1();
    SourceEnable::cos(false);
    Setpoints::vsetNow0();
}

PA_COLD void foldSay(uint32_t ma, uint32_t limitMa)
{
    Fault::raise(FAULT_ILIM_TRIP, (uint16_t)(ma > 65535u ? 65535u : ma), faultRuntimeSeverity(FAULT_ILIM_TRIP));
    s_overOn = false;
    Debug::printf("\r\n  FOLD TRIP: %lu mA over the %lu mA limit. K1 open, EN_COS low, VSET 0\r\n", (unsigned long)ma,
                  (unsigned long)limitMa);
}

void foldTrip(uint32_t ma, uint32_t limitMa)
{
    safeOrder();
    Acq::keepTrip();
    s_foldTrips++;
    s_fold.reset();
    foldSay(ma, limitMa);
}

PA_COLD void supplySay(const char *why)
{
    const uint32_t mv = s_haveVin ? s_vinMv : 0u;
    Fault::raise(FAULT_SUPPLY_DROP, (uint16_t)(mv > 65535u ? 65535u : mv), faultRuntimeSeverity(FAULT_SUPPLY_DROP));
    char a[12];
    Debug::printf("\r\n  SUPPLY DROP: %s, 24 V in %s V. K1 open, EN_COS low, VSET 0, EN_LMR low\r\n", why,
                  Debug::fixed(a, sizeof(a), (int32_t)mv, 3));
}

void supplyTrip(const char *why)
{
    safeOrder();
    Acq::keepTrip();
    SourceEnable::lmr(false);
    s_supplyTrips++;
    s_latched = false;
    supplySay(why);
}

PA_COLD void pumpSay(uint32_t mv, uint32_t out, uint32_t age)
{
    Fault::raise(FAULT_PUMP, (uint16_t)mv, faultRuntimeSeverity(FAULT_PUMP));
    char a[12], b[12];
    Debug::printf("\r\n  CHARGE PUMP LOW: %s V at OUT+ %s V, %lu ms ago. K1 open, EN_COS low, VSET 0\r\n", Debug::fixed(a, sizeof(a), (int32_t)mv, 3),
                  Debug::fixed(b, sizeof(b), (int32_t)out, 3), (unsigned long)age);
}

/* The range FETs lose their gate drive with the pump: the load would run through the 200 R shunt (hazard 1).
 * The pump and OUT+ of the same moment, and CFG_PUMP_LOW_MS between two measurements. Before, a reading from OUT+ 9.4 V was held against 14.9 V
 * in a start, and two passes were enough: output off with the pump right, 1 of 40 [V] 12-28. */
void pumpWatch(uint32_t now)
{
    uint32_t mv = 0u;
    bool     sat = false;
    const bool on   = SourceEnable::cosOn() && !ChargePump::testMode();
    const bool have = on && PumpMon::mv(mv, sat, CFG_PUMP_VMON_MAX_AGE_MS);
    const uint32_t out = PumpMon::outThen(), at = PumpMon::atMs();
    const bool low  = on && (!have || (!sat && mv < out + CFG_PUMP_K1_MIN_MV));
    if (!s_pumpLow.update(have ? at : now, low, CFG_PUMP_LOW_MS)) {
        return;
    }
    s_pumpLow.run = false;
    safeOrder();
    pumpSay(mv, out, now - at);
}

void onVin(bool ok, uint8_t, uint16_t code, void *)
{
    s_reqOpen = false;
    if (!ok) {
        return;
    }
    s_vinMv   = Fix::mulDiv<1000u, CFG_DIV_PSU_PPM, CFG_VREF_UV>(Adc51701::uvOf(code));
    s_vinMs   = millis();
    s_haveVin = true;
    s_low.update(s_vinMv);
}

PA_COLD void cmdFold(uint8_t argc, char **argv)
{
    if (argc >= 2) {
        if (argv[1][0] != '0' && argv[1][0] != '1') {
            Debug::print("  usage: fold [0|1]\r\n");
            return;
        }
        s_foldOn = argv[1][0] == '1';
        s_fold.reset();
    }
    Debug::printf("  fold %s, trip over limit + %u mA for %u ms, + %u mA for %u ms, trips %lu, reads %lu, max gap %lu us%s\r\n",
                  s_foldOn ? "on" : "off", (unsigned)CFG_ILIM_TRIP_MARGIN_MA, (unsigned)(CFG_ILIM_TRIP_SLOW_US / 1000u),
                  (unsigned)CFG_ILIM_FAST_MA, (unsigned)CFG_ILIM_TRIP_MS,
                  (unsigned long)s_foldTrips, (unsigned long)s_foldSamples, (unsigned long)s_foldMaxGapUs,
                  Protect::foldArmed() ? ", armed" : "");
}

void powerOff()
{
    s_power.reset();
    Setpoints::isetCap(ProtectLogic::PowerLimit::kNone);
}

/* Every current reading with the LDO on. No fresh voltage: the cap stays, OVP switches off a blind output. */
void powerSample(uint32_t dtUs, uint32_t ma)
{
    uint32_t mv;
    if (!SourceEnable::cosOn()) {
        powerOff();
        return;
    }
    if (!Ovp::outMv(mv, CFG_RAMP_OUT_MAX_MS)) {
        return;
    }
    const bool     was = Protect::powerLimited();
    const uint32_t cap = s_power.sample(dtUs, ma, mv, Setpoints::setLimitMa(), s_powerMw);
    const uint32_t low = LimitMode::cap(cap);
    Setpoints::isetCap(low, low < cap);
    Watchdog::powerOk();   /* only here: fresh current, fresh voltage, limit written */
    if (!was && Protect::powerLimited()) {
        s_powerHits++;
    }
}

PA_COLD void cmdPower(uint8_t argc, char **argv)
{
    uint32_t mw;
    if (argc >= 2) {
        if (!Setpoints::parseMilli(argv[1], mw) || mw < CFG_LDO_P_MIN_MW || mw > CFG_LDO_P_MAX_MW) {
            Debug::printf("  usage: power <%u..%u> W\r\n", (unsigned)(CFG_LDO_P_MIN_MW / 1000u), (unsigned)(CFG_LDO_P_MAX_MW / 1000u));
            return;
        }
        s_powerMw = mw;
    }
    char a[12], b[12];
    Debug::printf("  LDO %s W, limit %s W, current limit %lu of %lu mA%s, active %lu times\r\n",
                  Debug::fixed(a, sizeof(a), (int32_t)s_power.mw.ua(), 3), Debug::fixed(b, sizeof(b), (int32_t)s_powerMw, 3),
                  (unsigned long)Setpoints::limitMa(), (unsigned long)Setpoints::setLimitMa(),
                  Protect::powerLimited() ? ", POWER LIMIT" : "", (unsigned long)s_powerHits);
}

PA_COLD void cmdSupply(uint8_t, char **)
{
    char a[12];
    uint32_t mv;
    if (Protect::vinMv(mv, CFG_SUPPLY_MAX_AGE_MS)) {
        Debug::printf("  24 V in %s V", Debug::fixed(a, sizeof(a), (int32_t)mv, 3));
    } else {
        Debug::print("  24 V in no reading");
    }
    Debug::printf(", fault under %u mV, PSU_OK %s, PG_LMR %s, trips %lu\r\n", (unsigned)CFG_SUPPLY_LOW_MV,
                  digitalRead(PIN_PSU_OK) ? "high" : "low", SourceEnable::lmrGood() ? "high" : "low",
                  (unsigned long)s_supplyTrips);
}

}  // namespace

PA_COLD void Protect::fold(bool on)
{
    s_foldOn = on;
    s_fold.reset();
}

bool Protect::foldOn() { return s_foldOn; }

PA_COLD bool Protect::powerMw(uint32_t mw)
{
    if (mw < CFG_LDO_P_MIN_MW || mw > CFG_LDO_P_MAX_MW) {
        return false;
    }
    s_powerMw = mw;
    return true;
}

uint32_t Protect::powerMw() { return s_powerMw; }

uint32_t Protect::overMa() { return s_overMa; }
uint32_t Protect::overDelayUs() { return s_overUs; }
PA_COLD void Protect::overCurrent(uint32_t ma, uint32_t delayUs)
{
    s_overMa = ma;
    s_overUs = delayUs;
    s_overOn = false;
}

bool Protect::foldArmed() { return (s_foldOn || s_overMa < CFG_ISET_MAX_MA || LimitMode::watches()) && SourceEnable::cosOn() && Relay::k1Closed(); }

bool Protect::powerLimited() { return s_power.capMa != ProtectLogic::PowerLimit::kNone; }

bool Protect::vinMv(uint32_t &mv, uint32_t maxAgeMs)
{
    if (!s_haveVin || msSince(s_vinMs) > maxAgeMs) {
        return false;
    }
    mv = s_vinMv;
    return true;
}

/* What the unit's own 47 uF takes while the set voltage rises, 36 mA at most: no current of the device. CURR:PROT 20 mA turned the output
 * off at every start over 3.5 V with nothing connected */
static uint32_t ownMa()
{
    uint32_t      uv;
    const int32_t na = CapModel::gives();
    return na > 0 && CapModel::outUvNow(uv) ? (uint32_t)na / 1000000u : 0u;
}

void Protect::foldSample(uint32_t nowUs, uint32_t ua)
{
    const uint32_t dt = nowUs - s_foldMeanUs;
    s_foldMean.add((int32_t)ua, dt);
    s_foldMeanUs      = nowUs;
    const uint32_t ma = (s_foldMean.ua() + 500u) / 1000u;
    LimitMode::sample(dt, ma);
    powerSample(dt, ma);
    Setpoints::ccSample(ua);
    const uint32_t limit = Setpoints::limitMa();
    const bool charging = SourceEnable::cosOn() && Setpoints::rampCurrent(nowUs, ma, limit);   /* guard on or off */
    if (!foldArmed()) {
        s_fold.reset();
        s_foldLastUs = 0u;
        s_overOn     = false;
        return;
    }
    if (s_foldLastUs != 0u) {
        const uint32_t gap = nowUs - s_foldLastUs;
        if (gap > s_foldMaxGapUs) {
            s_foldMaxGapUs = gap;
        }
    }
    s_foldLastUs = nowUs;
    s_foldSamples++;
    s_foldLastMa = ma;
    if (s_foldOn && s_fold.sample(nowUs, charging && ma > limit ? limit : ma, limit)) {
        foldTrip(ma, limit);
        return;
    }
    if (s_overMa >= CFG_ISET_MAX_MA || ma <= s_overMa + ownMa()) {
        s_overOn = false;
    } else if (!s_overOn) {
        s_overOn = true;
        s_overAt = nowUs;
    } else if ((uint32_t)(nowUs - s_overAt) >= s_overUs) {
        foldTrip(ma, s_overMa);
    }
}

/* The tick interrupt has switched the output off (board/Watchdog): the modules follow, and it is told. */
PA_COLD static void watchdogTrip(WatchLogic::What w)
{
    safeOrder();
    const bool power = w == WatchLogic::Power;
    if (power) {
        Acq::dead();   /* single reads take over, the next start of the output begins a new stream */
    }
    Fault::raise(FAULT_WATCHDOG, power ? Watchdog::kPower : Watchdog::kLoop, faultRuntimeSeverity(FAULT_WATCHDOG));
    Debug::printf("\r\n  WATCHDOG: %s. K1 open, EN_COS low, VSET 0\r\n", power ? "no readings for the power limit" : "main loop held");
}

PA_COLD static void hseSay(uint32_t now)
{
    Fault::raise(FAULT_HSE_LOST, (uint16_t)(now / 1000u > 65535u ? 65535u : now / 1000u),
                 faultRuntimeSeverity(FAULT_HSE_LOST));
    Debug::print("\r\n  HSE LOST: clock not from the crystal. K1 open, EN_COS low, VSET 0, EN_LMR low\r\n");
}

void Protect::task()
{
    const uint32_t now = millis();
    if (const WatchLogic::What w = Watchdog::take()) {
        watchdogTrip(w);
    }
    /* F28 12-15: one software reboot in 10 ran with HSERDY clear after a clean boot (UART at half baud). With the
     * crystal gone every clock and every timed protection is wrong: output safe at once, latched until reset. */
    if (!s_hseLost && (RCC->CTLR & RCC_HSERDY) == 0u) {
        s_hseLost = true;
        safeOrder();
        SourceEnable::lmr(false);
        hseSay(now);
    }
    pumpWatch(now);
    if (Protect::powerLimited() && !SourceEnable::cosOn()) {
        powerOff();
    }
    if (!s_reqOpen && (uint32_t)(now - s_reqMs) >= CFG_SUPPLY_PERIOD_MS && Adc51701::read(CFG_ADC_CH_PSU, onVin, nullptr)) {
        s_reqOpen = true;
        s_reqMs   = now;
    }
    uint32_t   pa6 = 0u;
    const bool havePa6 = RailMon::vinMv(pa6, CFG_RAILS_MAX_AGE_MS);
    const bool railLow = s_railLow.update(now, havePa6 && pa6 < CFG_SUPPLY_LOW_MV, CFG_SUPPLY_RAIL_MS);
    if ((!s_haveVin || msSince(s_vinMs) > CFG_SUPPLY_MAX_AGE_MS) && havePa6) {
        s_vinMv   = pa6;   /* S15: the TPC51701 reading is missing: the MCU's own PSU_VMON reading stands in */
        s_vinMs   = now;
        s_haveVin = true;
        s_low.update(pa6);
    }
    if (!SourceEnable::lmrOn()) {
        s_latched = false;
        s_pgSeen  = false;
        s_okLow.run = false;
        s_pgLow.run = false;
        return;
    }
    if (SourceEnable::lmrGood()) {
        s_pgSeen = true;
    }
    /* PSU_OK watches the DC jack only: on a USB-C contract it is low, and the input rail itself is watched above */
    const bool okLow = s_okLow.update(now, digitalRead(PIN_PSU_OK) == 0 && !UsbPd::contractOk() && !UsbPd::regaining(), CFG_SUPPLY_OK_MS);
    /* LDO off: VPRE falls back slowly after a trip and PG_LMR reads low, no supply fault (26.93) */
    const bool pg = s_pgSeen && SourceEnable::cosOn() && !SourceEnable::lmrGood();
    uint32_t   out = 0u;
    const bool high = Ovp::outMv(out, CFG_SUPPLY_MAX_AGE_MS) &&
                      s_vpreHigh.explained(now, pg, out, s_foldMean.ua(), CFG_VPRE_UF, CFG_SUPPLY_PG_MS, CFG_SUPPLY_PG_MAX_MS);
    const bool pgLow = s_pgLow.update(now, pg && !high, CFG_SUPPLY_PG_MS);
    if (s_latched) {
        return;
    }
    if ((s_low.low && s_haveVin) || railLow) {
        s_latched = true;
        supplyTrip("24 V input low");
    } else if (okLow) {
        s_latched = true;
        supplyTrip("PSU_OK low");
    } else if (pgLow) {
        s_latched = true;
        supplyTrip("PG_LMR lost");
    }
}

PA_COLD_DATA const Console::Cmd Protect::cmds[] = {
    {"fold", "fold [0|1]: short guard", cmdFold},
    {"power", "power [W]: LDO power limit", cmdPower},
    {"atlimit", "atlimit [hold|fold|off] [ms]: at the current limit", LimitMode::cmd},
    {"supply", "supply: 24 V input", cmdSupply},
};
const uint8_t Protect::kCmdCount = (uint8_t)(sizeof(Protect::cmds) / sizeof(Protect::cmds[0]));
