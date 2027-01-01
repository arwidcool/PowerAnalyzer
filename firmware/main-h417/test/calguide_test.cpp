/*
 * calguide_test.cpp - the guided calibration on the real board/Cal.cpp and board/OutputSeq.cpp. A point for the set voltage or the
 * current limit moves the output itself. Saved or given up, the user's voltage and limit are back: by the new table, or by the old
 * one once it is read back. Also for the next OUTP ON, and on a unit that never was calibrated.
 */
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <vector>

#include "../src/board/Cal.cpp"
#include "../src/board/SourceMode.h"
#include "../src/board/ZeroAll.h"
#include "../src/board/ChargePump.h"

static int      g_bad;
static uint32_t g_ms = 1000u, g_uaNow, g_isetAsk, g_sends;
static bool     g_on = true;

static void check(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    g_bad += ok ? 0 : 1;
}

/* ---- the board */
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_ms * 1000u; }
int      digitalRead(uint32_t) { return 0; }
/* the DAC: 250 uV a code through the calibration in force, as Setpoints does it */
static uint16_t g_code, g_target;
static uint32_t g_goal;
uint16_t Setpoints::codeForMv(uint32_t mv, bool cal) { return (uint16_t)((cal ? Cal::vsetReqUv((int32_t)mv * 1000) : (int32_t)mv * 1000) / 250); }
int32_t  Setpoints::outUv(uint32_t code) { return Cal::outUvOf(code, (int32_t)code * 250); }
void     Setpoints::vsetRaw(uint16_t code) { g_code = g_target = code; g_goal = 0u; }
void     Setpoints::vsetMv(uint32_t mv) { vsetRaw(codeForMv(mv)); g_goal = mv; g_sends++; }
void     Setpoints::vsetJump(uint32_t mv) { vsetMv(mv); }
void     Setpoints::vsetNow0() { vsetRaw(0u); }
uint16_t Setpoints::vsetUserCode() { return g_code; }
uint16_t Setpoints::vsetCode() { return g_code; }
uint16_t Setpoints::vsetTargetCode() { return g_target; }
bool     Setpoints::vsetAtZero() { return g_code == 0u; }
uint32_t Setpoints::goalMv() { return g_goal; }
void     Setpoints::isetStart(bool) {}
void     Setpoints::isetSetUa(uint32_t ua, bool cal, bool) { g_uaNow = ua; g_isetAsk = cal ? Cal::isetReqUa(ua) : ua; g_sends++; }
uint32_t Ovp::limitMv() { return CFG_OVP_DEFAULT_MV; }
uint32_t Ovp::targetMv() { return g_code / 4u; }
bool     Ovp::outMv(uint32_t &mv, uint32_t) { mv = g_code / 4u; return true; }
void     Ovp::contact(bool) {}
const char *Relay::closeK1() { g_on = true; return nullptr; }
void     Relay::openK1() {}
void     Relay::letDown() {}
bool     Relay::holding() { return false; }
const char *SourceEnable::cos(bool on) { g_on = on; return nullptr; }
void     SourceEnable::lmr(bool) {}
bool     SourceEnable::lmrGood() { return true; }
bool     SelfTest::running() { return false; }
uint32_t SelfTest::postsMv() { return 0u; }
void     SelfTest::postsForget() {}
namespace SourceMode {
bool startAt(uint32_t &, uint32_t &) { return false; }
bool active() { return false; }
bool sequence() { return false; }
void newVoltage() {}
uint32_t stepUa() { return 0u; }
uint32_t topMv() { return 0u; }
uint32_t topUa() { return 0u; }
}
namespace ZeroAll { void cancel() {} }
ChargePump::Range ChargePump::asked() { return Range::Auto; }
bool     Relay::k1Closed() { return g_on; }
bool     Relay::discharging() { return false; }
bool     SourceEnable::cosOn() { return g_on; }
bool     SourceEnable::lmrOn() { return g_on; }
namespace Store {   /* keeps what was saved, by its magic number */
static Rec *s_r; static DoneFn s_f; static bool s_sv;
static std::map<uint32_t, std::vector<uint8_t>> s_rom;
bool     busy() { return s_r != nullptr; }
bool     load(Rec &r, DoneFn f) { s_r = &r; s_f = f; s_sv = false; return true; }
bool     save(Rec &r, DoneFn f) { s_r = &r; s_f = f; s_sv = true; return true; }
void     task()
{
    if (!s_r || g_ms % 20u) {   /* 20 ms a record */
        return;
    }
    Rec &r = *s_r;
    s_r = nullptr;
    if (s_sv) {
        s_rom[r.magic].assign(r.data, r.data + r.len);
        r.res = Ok;
    } else if (s_rom.count(r.magic)) {
        memcpy(r.data, s_rom[r.magic].data(), r.len);
        r.res = Ok;
    } else {
        r.res = Blank;
    }
    s_f(r);
}
uint32_t crc32(const uint8_t *, uint32_t) { return 0u; }
}
namespace Acq {
bool running() { return true; }
bool owns() { return true; }
bool start() { return true; }
void auxInCurrentSlot(bool) {}
}
namespace Adc51701 {
static DoneFn s_f; static uint8_t s_ch; static void *s_c;
bool     read(uint8_t ch, DoneFn f, void *c) { s_f = f; s_ch = ch; s_c = c; return true; }
void     task() { if (DoneFn f = s_f) { s_f = nullptr; f(true, s_ch, 30000u, s_c); } }
uint32_t uvOf(uint16_t code) { return code * 38u; }
}
namespace Ads1115 {
uint32_t streamMs() { return 0u; }
void     meanReset(Mean) {}
uint8_t  streamCh() { return 0u; }
uint32_t meanN(Mean) { return 0u; }
int32_t  meanOutUv(Mean) { return 0; }
void     captureStart(uint8_t) {}
void     captureEnd() {}
}
namespace Eeprom { void task() {} void cmd(uint8_t, char **) {} }
namespace I2c4 { void task() {} }
namespace Settings {
bool load(DoneFn) { return true; }
bool done() { return true; }
bool failed() { return false; }
uint32_t seq() { return 1u; }
const char *state() { return "ok"; }
void cmd(uint8_t, char **) {}
}
namespace ZeroSweep { void request() {} void yield() {} void show() {} void stop() {} bool running() { return false; } }
namespace ScpiBoard { void tableNew() {} }
const Console::Cmd SelfTest::cmds[] = {{"calsw", "", nullptr}, {"selftest", "", nullptr}};
int32_t CapModel::gives() { return 0; }
bool    CapModel::userZero() { return true; }
void    CapModel::show() {}
static int32_t  g_zl[3];
static uint32_t g_zn[3];
int32_t  *Retain::zlive() { return g_zl; }
uint32_t *Retain::zliveN() { return g_zn; }
int16_t  *Retain::zfine() { static int16_t z[2u * CFG_ZFINE_N + 2u]; return z; }
namespace Fault { void raise(uint8_t, uint16_t, Sev) {} }
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Error; }
void Console::more(bool (*)()) {}
namespace Debug {
void  print(const char *) {}
void  printf(const char *, ...) {}
char *fixed(char *b, size_t, int32_t, uint8_t) { b[0] = 0; return b; }
}
namespace Fmt { int format(char *d, size_t n, const char *f, ...) { va_list a; va_start(a, f); const int r = vsnprintf(d, n, f, a); va_end(a); return r; } }

static void run() { for (int k = 0; k < 4000; k++) { g_ms++; Cal::task(); Adc51701::task(); } }
static void user()   /* 5 V, 0.1 A, on */
{
    OutputSeq::off();
    (void)OutputSeq::setUa(100000u);
    (void)OutputSeq::setMv(5000u);
    g_on = true;   /* LDO on and relay closed, as by the console: taken over at once */
    (void)OutputSeq::on();
}
/* both points of the set voltage: the meter reads 1 + e V and 14 + e V. The page asks VOLT? all the time */
static bool volts(int e)
{
    bool ok = Cal::guidePoint(0u, 1u) == nullptr;
    (void)OutputSeq::mv();
    ok &= Cal::guideValue(1000000u + e) == nullptr && Cal::guidePoint(0u, 2u) == nullptr && g_code == 56000u;
    (void)OutputSeq::mv();
    return ok && Cal::guideValue(14000000u + e) == nullptr;
}
static void is(const char *what, uint16_t code)
{
    char b[160];
    snprintf(b, sizeof(b), "%s: DAC %u, right %u; VOLT? %u mV, CURR? %u uA, limit %u", what, g_code, code, (unsigned)OutputSeq::mv(), (unsigned)OutputSeq::ua(), (unsigned)g_uaNow);
    check(g_code == code && OutputSeq::mv() == 5000u && OutputSeq::ua() == 100000u && g_uaNow == 100000u, b);
}

int main()
{
    (void)Cal::begin();
    run();
    /* never calibrated: given up is the plain law again */
    user();
    is("5 V set, never calibrated", 20000u);
    check(volts(40000), "voltage points, 40 mV off");
    check(Cal::guideAbort() == nullptr, "given up");
    run();
    is("... the plain law", 20000u);
    /* saved: by the new table */
    user();
    check(volts(40000) && Cal::guideSave(0u) == nullptr, "voltage points, 40 mV off, saved");
    run();
    is("... by the new table, 40 mV less", 19840u);
    /* given up: the table saved before is the right one, and it is there only some time later */
    user();
    check(volts(-200000), "voltage points, 200 mV off");
    check(Cal::guideAbort() == nullptr && Store::busy(), "given up, the old table is being read");
    is("... at once", Setpoints::codeForMv(5000u));
    run();
    is("... once it is read: the old table", 19840u);
    /* the output goes off right behind it, as the page does */
    user();
    check(volts(-200000) && Cal::guideAbort() == nullptr, "given up again ...");
    OutputSeq::off();
    run();
    check(OutputSeq::mv() == 5000u, "... and off: OUTP ON comes with 5 V, not 14");
    /* the limit */
    for (const bool save : {true, false}) {
        user();
        check(Cal::guidePoint(7u, 5u) == nullptr && g_uaNow == 3000000u && Cal::guideValue(3001000000u) == nullptr, "limit, point 5: the unit sets 3 A");
        check((save ? Cal::guideSave(0u) : Cal::guideAbort()) == nullptr, save ? "saved" : "given up");
        run();
        is("... the limit is 0.1 A again", 19840u);
    }
    /* a voltage set by the user while the old table is read stays */
    user();
    check(volts(-200000) && Cal::guideAbort() == nullptr && OutputSeq::setMv(3000u) == nullptr, "given up, 3 V set at once");
    run();
    check(OutputSeq::mv() == 3000u && g_code == Setpoints::codeForMv(3000u), "... 3 V by the old table");
    /* a current range's point leaves the output alone */
    user();
    g_sends = 0u;
    check(Cal::guidePoint(4u, 1u) == nullptr, "LOW, point 1");
    run();
    check(Cal::guideValue(10000u) == nullptr && Cal::guideSave(0u) == nullptr, "... saved");
    run();
    check(g_sends == 0u && OutputSeq::mv() == 5000u, "nothing was set");
    puts(g_bad ? "CALGUIDE FAIL" : "CALGUIDE PASS");
    return g_bad != 0;
}
