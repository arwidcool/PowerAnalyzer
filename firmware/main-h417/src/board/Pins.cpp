#include "board/Pins.h"
#include "system/Fmt.h"


#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_pins.h"
#include "pa_cold.h"

namespace {

struct Row {
    uint8_t     pin;
    uint8_t     level;   /* the safe level, driven push-pull */
    const char *net;
    bool        handed;  /* driven here first, then owned by another module: verify checks the mode only */
};

const Row kRows[] = {
    {PIN_MOS_CTR1, LOW, "MOS_CTR1", true},   /* owned by ChargePump (range) */
    {PIN_MOS_CTR2, LOW, "MOS_CTR2", true},
    {PIN_CHRG_PWM, LOW, "CHRG_PWM", true},  /* pump FET gate: no pull, high burns the 470 R. Owned by ChargePump (TIM11) */
    {PIN_EN_COS,   LOW, "EN_COS",   true},  /* R36 10 k is too weak: R71 current via D15 lifts it to 0.44 V and half-opens Q13. Owned by SourceEnable */
    {PIN_RELAY_CTRL,     LOW, "RELAY_CTRL",     true},   /* K1 open. Owned by Relay */
    {PIN_RELAY_CTRL_FET, LOW, "RELAY_CTRL_FET", true},   /* RLY1 open. Owned by Relay */
    {PIN_RLY_FET,        LOW, "RLY_FET",        true},   /* discharge FET off. Owned by Relay */
};
constexpr uint8_t kRowCount = sizeof(kRows) / sizeof(kRows[0]);

const char *pinName(uint8_t pin, char *buf, size_t n)
{
    Fmt::format(buf, n, "P%c%u", 'A' + (pin >> 4), (unsigned)(pin & 15u));
    return buf;
}

PA_COLD void cmdPins(uint8_t, char **)
{
    char p[6];
    for (uint8_t i = 0; i < kRowCount; i++) {
        const Row &r = kRows[i];
        Debug::printf("  %-5s %-12s %-10s %s\r\n", pinName(r.pin, p, sizeof(p)), r.net,
                      pinModeName(pinModeRead(r.pin)), digitalRead(r.pin) ? "high" : "low");
    }
}

}  // namespace

PA_COLD Ladder::Status Pins::begin()
{
    safeAll();
    return Ladder::OK;
}

PA_COLD Ladder::Status Pins::verify(char *detail, size_t n)
{
    for (uint8_t i = 0; i < kRowCount; i++) {
        const Row &r = kRows[i];
        if (r.handed) {
            continue;   /* its owner's rung checks it */
        }
        if (pinModeRead(r.pin) != OUTPUT || (uint8_t)digitalRead(r.pin) != r.level) {
            char p[6];
            Fmt::format(detail, n, "%s %s not held %s", pinName(r.pin, p, sizeof(p)), r.net, r.level ? "high" : "low");
            return Ladder::FAIL;
        }
    }
    Fmt::format(detail, n, "%u controls driven", kRowCount);
    return Ladder::OK;
}

void Pins::safeAll()
{
    for (uint8_t i = 0; i < kRowCount; i++) {
        digitalWrite(kRows[i].pin, kRows[i].level);   /* output register first: no glitch */
        pinMode(kRows[i].pin, OUTPUT);
        digitalWrite(kRows[i].pin, kRows[i].level);
    }
}

PA_COLD_DATA const Console::Cmd Pins::cmds[] = {
    {"pins", "held-low controls: mode and level", cmdPins},
};
const uint8_t Pins::kCmdCount = (uint8_t)(sizeof(Pins::cmds) / sizeof(Pins::cmds[0]));
