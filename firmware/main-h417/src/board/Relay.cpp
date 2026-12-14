#include "board/Relay.h"
#include "system/Fmt.h"

#include <string.h>

#include "board/Ovp.h"
#include "board/SelfTest.h"
#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"
#include "board_pins.h"

namespace {

bool s_closed;

void drive(uint8_t pin, bool high)
{
    digitalWrite(pin, high ? HIGH : LOW);   /* output register first: no glitch */
    pinMode(pin, OUTPUT);
    digitalWrite(pin, high ? HIGH : LOW);
}

void cmdK1(uint8_t argc, char **argv)
{
    char a[12], b[12];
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
    Debug::printf("  K1 %s (RELAY_CTRL %s), discharge off, setpoint %s V", s_closed ? "closed" : "open",
                  digitalRead(PIN_RELAY_CTRL) ? "high" : "low",
                  Debug::fixed(a, sizeof(a), (int32_t)Ovp::targetMv(), 3));
    if (have) {
        Debug::printf(", OUT+ %s V", Debug::fixed(b, sizeof(b), (int32_t)out, 3));
    }
    Debug::print("\r\n");
}

}  // namespace

void Relay::openK1()
{
    digitalWrite(PIN_RELAY_CTRL, LOW);
    s_closed = false;
}

const char *Relay::closeK1()
{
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
    digitalWrite(PIN_RELAY_CTRL, HIGH);
    s_closed = true;
    return nullptr;
}

bool Relay::k1Closed() { return s_closed; }

void Relay::task()
{
    if (s_closed && !SourceEnable::cosOn()) {
        openK1();
        Debug::print("\r\n  K1 open: LDO off\r\n");
    }
}

void Relay::safe()
{
    drive(PIN_RELAY_CTRL, false);
    drive(PIN_RELAY_CTRL_FET, false);
    drive(PIN_RLY_FET, false);
    s_closed = false;
}

Ladder::Status Relay::begin()
{
    safe();
    return Ladder::OK;
}

Ladder::Status Relay::verify(char *detail, size_t n)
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
    if (digitalRead(PIN_RELAY_CTRL_FET) || digitalRead(PIN_RLY_FET)) {
        Fmt::format(detail, n, "discharge path not off");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "K1 %s, RLY1 and RLY_FET off", s_closed ? "closed" : "open");
    return Ladder::OK;
}

const Console::Cmd Relay::cmds[] = {
    {"k1", "k1 [0|1]: output relay, OUT+ to the posts", cmdK1},
};
const uint8_t Relay::kCmdCount = (uint8_t)(sizeof(Relay::cmds) / sizeof(Relay::cmds[0]));
