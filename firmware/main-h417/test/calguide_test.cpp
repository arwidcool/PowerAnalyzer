/*
 * calguide_test.cpp - the guided calibration on the real board/Cal.cpp. A point for the set voltage or the current limit moves the
 * output itself. When the calibration is saved or given up with the output still on, what VOLT? and CURR? say is in force again.
 */
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../src/board/Cal.cpp"

static int      g_bad;
static uint32_t g_ms = 1000u, g_mv, g_ua, g_mvNow, g_uaNow, g_sends;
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
namespace OutputSeq {
St          state() { return g_on ? St::On : St::Off; }
uint32_t    mv() { return g_mv; }
uint32_t    ua() { return g_ua; }
uint32_t    maxMv() { return CFG_VOUT_MAX_MV; }
uint32_t    maxUa() { return CFG_ISET_MAX_MA * 1000u; }
const char *setMv(uint32_t v) { g_mv = v; g_mvNow = g_on ? v : g_mvNow; g_sends++; return nullptr; }
const char *setUa(uint32_t v) { g_ua = v; g_uaNow = g_on ? v : g_uaNow; g_sends++; return nullptr; }
}
void     Setpoints::isetSetUa(uint32_t ua, bool, bool) { g_uaNow = ua; }
void     Setpoints::vsetRaw(uint16_t code) { g_mvNow = code; }
uint16_t Setpoints::codeForMv(uint32_t mv, bool) { return (uint16_t)mv; }
uint32_t Setpoints::goalMv() { return g_mv; }
uint32_t Ovp::limitMv() { return CFG_OVP_DEFAULT_MV; }
bool     Ovp::outMv(uint32_t &mv, uint32_t) { mv = g_mvNow; return true; }
bool     Relay::k1Closed() { return g_on; }
bool     Relay::discharging() { return false; }
bool     SourceEnable::cosOn() { return g_on; }
bool     SourceEnable::lmrOn() { return g_on; }
namespace Store {
static Rec *s_r; static DoneFn s_f; static bool s_sv;
bool     busy() { return s_r != nullptr; }
bool     load(Rec &r, DoneFn f) { s_r = &r; s_f = f; s_sv = false; return true; }
bool     save(Rec &r, DoneFn f) { s_r = &r; s_f = f; s_sv = true; return true; }
void     task() { if (s_r) { Rec &r = *s_r; s_r = nullptr; r.res = s_sv ? Ok : Blank; r.seq += s_sv ? 1u : 0u; s_f(r); } }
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
namespace ZeroSweep { void request() {} void yield() {} void show() {} }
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
static void user() { g_on = true; g_mv = g_mvNow = 5000u; g_ua = g_uaNow = 100000u; }

int main()
{
    (void)Cal::begin();
    run();
    for (const bool save : {true, false}) {
        char what[96];
        user();
        check(Cal::guidePoint(7u, 5u) == nullptr && g_uaNow == 3000000u, "limit, point 5: the unit sets 3 A");
        check(Cal::guideValue(3001000000u) == nullptr, "... its value is taken");
        check(save ? Cal::guideSave(0u) == nullptr : Cal::guideAbort() == nullptr, save ? "saved" : "given up");
        run();
        snprintf(what, sizeof(what), "the limit is the user's 0.1 A again: %.3f A", g_uaNow / 1e6);
        check(g_uaNow == 100000u && g_ua == 100000u, what);

        user();
        check(Cal::guidePoint(0u, 1u) == nullptr && Cal::guideValue(1001000u) == nullptr && Cal::guidePoint(0u, 2u) == nullptr && g_mvNow == 14000u,
              "set voltage, both points: the unit sets 14 V");
        check(Cal::guideValue(14005000u) == nullptr, "... their values are taken");
        check(save ? Cal::guideSave(0u) == nullptr : Cal::guideAbort() == nullptr, save ? "saved" : "given up");
        run();
        snprintf(what, sizeof(what), "the voltage is the user's 5 V again: %.3f V", g_mvNow / 1e3);
        check(g_mvNow == 5000u && g_mv == 5000u && g_uaNow == 100000u, what);
    }
    /* a current range's point leaves the output alone */
    user();
    g_sends = 0u;
    check(Cal::guidePoint(4u, 1u) == nullptr, "LOW, point 1");
    run();
    check(Cal::guideValue(10000u) == nullptr && Cal::guideSave(0u) == nullptr, "... saved");
    run();
    check(g_sends == 0u && g_mvNow == 5000u && g_uaNow == 100000u, "nothing was set");
    puts(g_bad ? "CALGUIDE FAIL" : "CALGUIDE PASS");
    return g_bad != 0;
}
