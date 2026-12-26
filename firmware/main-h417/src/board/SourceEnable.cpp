#include "board/SourceEnable.h"
#include "system/Fmt.h"

#include <string.h>

#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board/ChargePump.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "board/SelfTest.h"
#include "board/Setpoints.h"
#include "board/UsbPd.h"   /* S15-PD */
#include "board/Watchdog.h"
#include "net/FwUpdate.h"

#include "board_pins.h"
#include "pa_cold.h"

namespace {

bool     s_on     = false;
bool     s_cos    = false;
bool     s_pgLast = false;
uint32_t s_edgeMs = 0;   /* millis() at the last enable change */

PA_COLD void report()
{
    Debug::printf("  EN_LMR %s, PG_LMR %s, EN_COS %s\r\n", s_on ? "high (buck on)" : "low (buck off)",
                  digitalRead(PIN_PG_LMR) ? "high" : "low", s_cos ? "high (LDO on)" : "low (LDO off)");
}

PA_COLD void cmdEn(uint8_t argc, char **argv)
{
    const bool isLmr = argc >= 2 && strcmp(argv[1], "lmr") == 0;
    const bool isCos = argc >= 2 && strcmp(argv[1], "cos") == 0;
    const bool v1    = argc >= 3 && strcmp(argv[2], "1") == 0;
    const bool v0    = argc >= 3 && strcmp(argv[2], "0") == 0;
    if ((argc >= 2 && !isLmr && !isCos) || (argc >= 3 && !v0 && !v1)) {
        Debug::printf("  en lmr|cos [0|1]\r\n");
        return;
    }
    if (isLmr && argc >= 3) {
        SourceEnable::lmr(v1);
    }
    if (isCos && argc >= 3) {
        const char *why = SourceEnable::cos(v1);
        if (why != nullptr) {
            Debug::printf("  refused: %s\r\n", why);
        } else if (v1 && !SourceEnable::cosOn() && SelfTest::running()) {
            Debug::printf("  self-test first, LDO on if it passes\r\n");
            return;
        }
    }
    report();
}

}  // namespace

void SourceEnable::lmr(bool on)
{
    if (!on) {
        cos(false);   /* reverse order off */
    }
    digitalWrite(PIN_EN_LMR, on ? HIGH : LOW);
    s_on     = on;
    s_edgeMs = millis();
}

namespace {

const char *cosGate()
{
    if (const char *no = FwUpdate::holds()) return no;
    if (Relay::discharging()) return "discharge on: dis 0 first";
    if (!s_on) return "buck off: en lmr 1 first";
    if (!SourceEnable::lmrGood()) return "PG_LMR low";
    if (!Setpoints::isetArmed()) return "ISET not set since power-up: iset raw <code> first";
    if (!Setpoints::vsetAtZero()) return "VSET not at 0: vset raw 0 first (it ramps up after enable)";
    if (const char *pd = UsbPd::sourceGate()) return pd;   /* S15-PD: on USB-C alone, 21 or 20 V at 3 A only */
    return nullptr;
}

}  // namespace

const char *SourceEnable::cos(bool on)
{
    if (on) {
        if (s_cos) return nullptr;                  /* already on */
        if (const char *why = cosGate()) return why;
        Watchdog::arm();   /* checked in cosApply(), after the self-test */
        if (!ChargePump::testMode()) ChargePump::pump(true);   /* F28: the range FETs need it before K1 closes (hazard 1); up by the self-test's end */
        return SelfTest::requestEnable();           /* EN_COS follows in cosApply() if the test passes */
    }
    if (s_cos && !(Setpoints::vsetGentleOn() && Setpoints::vsetAtZero())) {   /* the 47 uF empties back through the shunts: the range that reads it, before it starts. After the zero sweep it is empty */
        uint32_t irq;
        __asm volatile("csrr %0, 0x800" : "=r"(irq));
        __disable_irq();
        RangeCmp::moveStart(false, false);
        __asm volatile("csrw 0x800, %0" : : "r"(irq));
    }
    digitalWrite(PIN_EN_COS, LOW);
    s_cos = false;
    SelfTest::cancelEnable();   /* an enable still in its self-test does not come on later */
    return nullptr;
}

const char *SourceEnable::cosApply()
{
    if (const char *why = cosGate()) return why;
    if (const char *why = ChargePump::notUp()) return why;   /* owner 2026-12-16: pump voltage checked before the output */
    if (const char *why = Watchdog::notReady()) return why;
    Watchdog::powerOk();   /* counts from here */
    digitalWrite(PIN_EN_COS, HIGH);
    s_cos = true;
    return nullptr;
}

bool SourceEnable::cosOn() { return s_cos; }
bool SourceEnable::lmrOn() { return s_on; }
bool SourceEnable::lmrGood() { return digitalRead(PIN_PG_LMR) != 0; }

void SourceEnable::task()
{
    const bool pg = lmrGood();
    if (pg != s_pgLast) {
        s_pgLast = pg;
        if (!pg && s_cos) {
            /* Not a fault: the tracking path moves FB_LM when the output steps up, so PG_LMR dips for a few ms
             * (S4 2026-12-13: 9 ms at vout 1 -> 5). PG_LMR gates the enable only. */
            Debug::printf("\r\n  note: PG_LMR low with the LDO on (VPRE tracking step)\r\n");
        }
        Debug::printf("\r\n  PG_LMR %s, %lu ms after EN_LMR went %s\r\n", pg ? "HIGH" : "LOW",
                      (unsigned long)(millis() - s_edgeMs), s_on ? "high" : "low");
    }
}

void SourceEnable::safe() { lmr(false); }   /* EN_COS off, then EN_LMR off */

PA_COLD Ladder::Status SourceEnable::begin()
{
    digitalWrite(PIN_EN_LMR, LOW);   /* output register first: no glitch */
    pinMode(PIN_EN_LMR, OUTPUT);
    pinMode(PIN_PG_LMR, INPUT);      /* 10 k pull-up on the board */
    digitalWrite(PIN_EN_COS, LOW);   /* Pins drove it low first; now owned here */
    pinMode(PIN_EN_COS, OUTPUT);
    s_cos = false;
    lmr(false);
    s_pgLast = lmrGood();
    return Ladder::OK;
}

PA_COLD Ladder::Status SourceEnable::verify(char *detail, size_t n)
{
    if (pinModeRead(PIN_EN_LMR) != OUTPUT || (digitalRead(PIN_EN_LMR) != 0) != s_on) {
        Fmt::format(detail, n, "EN_LMR not driven %s", s_on ? "high" : "low");
        return Ladder::FAIL;
    }
    if (pinModeRead(PIN_EN_COS) != OUTPUT || (digitalRead(PIN_EN_COS) != 0) != s_cos) {
        Fmt::format(detail, n, "EN_COS not driven %s", s_cos ? "high" : "low");
        return Ladder::FAIL;
    }
    if (s_cos && !s_on) {
        Fmt::format(detail, n, "EN_COS high with the buck off");
        return Ladder::FAIL;
    }
    if (!s_on && lmrGood()) {
        Fmt::format(detail, n, "PG_LMR high with the buck off");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "EN_LMR %s, PG_LMR %s, EN_COS %s", s_on ? "high" : "low", lmrGood() ? "high" : "low",
             s_cos ? "high" : "low");
    return Ladder::OK;
}

PA_COLD_DATA const Console::Cmd SourceEnable::cmds[] = {
    {"en", "en lmr|cos [0|1]: output buck or LDO, interlocked", cmdEn},
};
const uint8_t SourceEnable::kCmdCount = (uint8_t)(sizeof(SourceEnable::cmds) / sizeof(SourceEnable::cmds[0]));
