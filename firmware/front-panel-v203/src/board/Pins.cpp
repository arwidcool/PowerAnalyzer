#include "board/Pins.h"

#include "board_config.h"
#include "board_pins.h"
#include "board/Retain.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"
#include "system/Hal.h"

/* src/loader/Loader.cpp drives these by number before the firmware runs: change both together. */
static_assert(PIN_PWR_HOLD == PA3 && PIN_LED_MCU == PA8 && PIN_TX_TO_BOARD == PA9 && PIN_LED_PWR == PB15 &&
                  PIN_DEBUG_TX == PA5 && PIN_DEBUG_RX == PB5 && PIN_PWM_BACKLIGHT == PB6 && CFG_TIM4_HZ == 25000u,
              "loader pins");
static_assert(CFG_BKP_POWER_MAGIC == 0xA5u && CFG_AFIO_PCFR2_USART4_RM0 == (1u << 16) && CFG_LINK_BAUD == 1000000u,
              "loader copies of these");

namespace {

struct Pin {
    uint8_t     pin;
    const char *net;
    uint8_t     mode;
    uint8_t     level;   /* outputs: the safe level; inputs: unused */
};

/* Nets from the panel netlist 2026-11-26b. Pins owned by a module (debug UART) or the chip (SWD, crystals, BOOT1)
 * are not here. PWR_HOLD is first and handled by begin(). */
PA_COLD_DATA const Pin kPins[] = {
    {PIN_PWR_HOLD,      "PWR_HOLD",      OUTPUT,            LOW },
    {PIN_TX_TO_BOARD,   "TX_TO_BOARD",   OUTPUT,            LOW },   /* low until the H417's HELLO */
    {PIN_RX_FROM_BOARD, "RX_FROM_BOARD", INPUT,             LOW },   /* 100 k pull-down on the panel */
    {PIN_INT_CH,        "INT_CH",        INPUT,             LOW },   /* high-Z until the H417 is up */
    {PIN_LED_MCU,       "LED_MCU",       OUTPUT,            LOW },   /* LED data low = dark */
    {PIN_LED_PWR,       "LED_PWR",       OUTPUT,            LOW },
    {PIN_PWM_BACKLIGHT, "PWM_BACKLIGHT", OUTPUT,            LOW },   /* backlight off */
    {PIN_FAN_PWM,       "FAN_PWM",       OUTPUT,            LOW },   /* fan stopped */
    {PIN_BUZZER_PWM,    "BUZZER_PWM",    OUTPUT,            LOW },
    {PIN_KEY_ROW1,      "KEY_ROW1",      OUTPUT_OPEN_DRAIN, HIGH},   /* rows released */
    {PIN_KEY_ROW2,      "KEY_ROW2",      OUTPUT_OPEN_DRAIN, HIGH},
    {PIN_KEY_ROW3,      "KEY_ROW3",      OUTPUT_OPEN_DRAIN, HIGH},
    {PIN_KEY_ROW4,      "KEY_ROW4",      OUTPUT_OPEN_DRAIN, HIGH},
    {PIN_KEY_ROW5,      "KEY_ROW5",      OUTPUT_OPEN_DRAIN, HIGH},
    {PIN_KEY_COL1,      "KEY_COL1",      INPUT_PULLUP,      LOW },
    {PIN_KEY_COL2,      "KEY_COL2",      INPUT_PULLUP,      LOW },
    {PIN_KEY_COL3,      "KEY_COL3",      INPUT_PULLUP,      LOW },
    {PIN_KEY_COL4,      "KEY_COL4",      INPUT_PULLUP,      LOW },
    {PIN_KEY_COL5,      "KEY_COL5",      INPUT_PULLUP,      LOW },
    {PIN_PWR_KEY,       "PWR_KEY",       INPUT,             LOW },   /* 100 k pull-down on the panel */
    {PIN_ENC_A,         "ENC_A",         INPUT,             LOW },   /* pull-ups on the panel */
    {PIN_ENC_B,         "ENC_B",         INPUT,             LOW },
    {PIN_FAN_TACH,      "FAN_TACH",      INPUT,             LOW },
    {PIN_IN_PSU_V,      "IN_PSU_V",      INPUT_ANALOG,      LOW },
    {PIN_OUT_PSU_V,     "OUT_PSU_V",     INPUT_ANALOG,      LOW },
    {PIN_NTC,           "NTC",           INPUT_ANALOG,      LOW },
    {PIN_SPARE_PC13,    "PC13 (no net)", INPUT_PULLDOWN,    LOW },
    {PIN_SPARE_PA12,    "PA12 (no net)", INPUT_PULLDOWN,    LOW },
};
constexpr uint8_t kCount = sizeof(kPins) / sizeof(kPins[0]);

bool    s_handed;      /* the modules are up: a timer or the UART drives its pin now */
uint8_t s_holdLevel;   /* what PWR_HOLD should read back */
uint8_t s_light;       /* backlight %, saved beside it */

/* Push-pull pins a peripheral takes over at its rung. TX_TO_BOARD goes back and forth with the link. */
bool taken(uint8_t pin)
{
    return pin == PIN_LED_MCU || pin == PIN_LED_PWR || pin == PIN_PWM_BACKLIGHT || pin == PIN_FAN_PWM ||
           pin == PIN_BUZZER_PWM || (pin == PIN_TX_TO_BOARD && pinModeRead(pin) == ALTERNATE);
}

/* The loader already drives the backlight: TIM4 keeps it until Backlight::begin() takes over. */
bool lit(uint8_t pin) { return pin == PIN_PWM_BACKLIGHT && s_light != 0u && pinModeRead(pin) == ALTERNATE; }

bool isOutput(uint8_t mode) { return mode == OUTPUT || mode == OUTPUT_OPEN_DRAIN; }

void apply(const Pin &p, uint8_t level)
{
    if (isOutput(p.mode)) {
        digitalWrite(p.pin, level);   /* level first: the pin comes up at it */
    }
    pinMode(p.pin, p.mode);
}

void bkpOpen()
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    PWR->CTLR |= PWR_CTLR_DBP;   /* backup-domain write access; no backup-domain reset here (it would wipe the RTC) */
}

void save()   /* the link's interrupt sets the light, the main loop the power */
{
    const uint32_t m = Hal::irqDisable();
    BKP->DATAR1      = (uint16_t)((CFG_BKP_POWER_MAGIC << 8) | (s_light << 1) | s_holdLevel);
    Hal::irqRestore(m);
}

/* The level saved before a non-power-on reset, or LOW. The backlight's too. */
uint8_t savedHold()
{
    const Hal::Reset why = Hal::resetCause();
    if (why != Hal::Reset::Watchdog && why != Hal::Reset::Software) {
        return LOW;
    }
    if (why == Hal::Reset::Watchdog && !Retain::kept()) {   /* a watchdog reset leaves the RAM: power was gone */
        return LOW;
    }
    const uint16_t v = BKP->DATAR1;
    if ((v >> 8) != CFG_BKP_POWER_MAGIC || (v & 1u) == 0u) {
        return LOW;
    }
    s_light = (uint8_t)((v & 0xFFu) >> 1);
    return HIGH;
}

}  // namespace

PA_COLD Ladder::Status Pins::begin()
{
    bkpOpen();
    setPowerHold(savedHold() == HIGH);
    for (uint8_t i = 1u; i < kCount; i++) {
        if (!lit(kPins[i].pin)) {
            apply(kPins[i], kPins[i].level);
        }
    }
    return Ladder::OK;
}

void Pins::setPowerHold(bool on)
{
    s_holdLevel  = on ? HIGH : LOW;
    digitalWrite(PIN_PWR_HOLD, s_holdLevel);
    pinMode(PIN_PWR_HOLD, OUTPUT);
    save();
}

void Pins::saveLight(uint8_t percent)
{
    s_light = percent;
    save();
}

uint8_t Pins::light() { return s_light; }

bool Pins::powerHold() { return s_holdLevel == HIGH; }

PA_COLD Ladder::Status Pins::verify(char *detail, size_t n)
{
    for (uint8_t i = 0u; i < kCount; i++) {
        const Pin &p = kPins[i];
        if (s_handed && taken(p.pin)) {
            if (pinModeRead(p.pin) != ALTERNATE) {
                Fmt::format(detail, n, "%s mode %s, not af", p.net, pinModeName(pinModeRead(p.pin)));
                return Ladder::FAIL;
            }
            continue;
        }
        if (!s_handed && lit(p.pin)) {
            continue;
        }
        const uint8_t m   = pinModeRead(p.pin);
        const bool    key = s_handed && ((p.mode == OUTPUT_OPEN_DRAIN && (m == INPUT_PULLUP || m == INPUT)) || (p.mode == INPUT_PULLUP && m == INPUT));
        if (m != p.mode && !key) {   /* rows and columns are held high or let go once the keys are read */
            Fmt::format(detail, n, "%s mode %s", p.net, pinModeName(pinModeRead(p.pin)));
            return Ladder::FAIL;
        }
        const uint8_t want = (i == 0u) ? s_holdLevel : p.level;
        if (p.mode == OUTPUT && digitalRead(p.pin) != want) {
            Fmt::format(detail, n, "%s reads %d", p.net, digitalRead(p.pin));
            return Ladder::FAIL;
        }
    }
    Fmt::format(detail, n, "%u pins, PWR_HOLD %s (%s reset)", (unsigned)kCount, s_holdLevel ? "on" : "off",
                Hal::resetName(Hal::resetCause()));
    return Ladder::OK;
}

void Pins::handOver() { s_handed = true; }

void Pins::safeAll()
{
    s_handed = false;
    s_light  = 0u;
    setPowerHold(false);
    for (uint8_t i = 1u; i < kCount; i++) {
        apply(kPins[i], kPins[i].level);
    }
}

PA_COLD static void cmdPins(uint8_t, char **)
{
    for (uint8_t i = 0u; i < kCount; i++) {
        const Pin &p = kPins[i];
        Debug::printf("  %-14s P%c%-2u %-7s %d\r\n", p.net, (char)('A' + (p.pin >> 4)), (unsigned)(p.pin & 15u),
                      pinModeName(pinModeRead(p.pin)), digitalRead(p.pin));
    }
}

PA_COLD_DATA const Console::Cmd Pins::cmds[] = {
    {"pins", "every panel pin: net, mode, level", cmdPins},
};
const uint8_t Pins::kCmdCount = sizeof(Pins::cmds) / sizeof(Pins::cmds[0]);
