#include "board/Pins.h"

#include <stdio.h>

#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_pins.h"

namespace {

struct Row {
    uint8_t     pin;
    uint8_t     level;   /* the safe level, driven push-pull */
    const char *net;
};

const Row kRows[] = {
    {PIN_MOS_CTR1, LOW, "MOS_CTR1"},
    {PIN_MOS_CTR2, LOW, "MOS_CTR2"},
};
constexpr uint8_t kRowCount = sizeof(kRows) / sizeof(kRows[0]);

const char *pinName(uint8_t pin, char *buf, size_t n)
{
    snprintf(buf, n, "P%c%u", 'A' + (pin >> 4), (unsigned)(pin & 15u));
    return buf;
}

void cmdPins(uint8_t, char **)
{
    char p[6];
    for (uint8_t i = 0; i < kRowCount; i++) {
        const Row &r = kRows[i];
        Debug::printf("  %-5s %-12s %-10s %s\r\n", pinName(r.pin, p, sizeof(p)), r.net,
                      pinModeName(pinModeRead(r.pin)), digitalRead(r.pin) ? "high" : "low");
    }
}

}  // namespace

Ladder::Status Pins::begin()
{
    safeAll();
    return Ladder::OK;
}

Ladder::Status Pins::verify(char *detail, size_t n)
{
    for (uint8_t i = 0; i < kRowCount; i++) {
        const Row &r = kRows[i];
        if (pinModeRead(r.pin) != OUTPUT || (uint8_t)digitalRead(r.pin) != r.level) {
            char p[6];
            snprintf(detail, n, "%s %s not held %s", pinName(r.pin, p, sizeof(p)), r.net, r.level ? "high" : "low");
            return Ladder::FAIL;
        }
    }
    snprintf(detail, n, "%u unpulled controls held safe", kRowCount);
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

const Console::Cmd Pins::cmds[] = {
    {"pins", "unpulled controls: mode and level", cmdPins},
};
const uint8_t Pins::kCmdCount = (uint8_t)(sizeof(Pins::cmds) / sizeof(Pins::cmds[0]));
