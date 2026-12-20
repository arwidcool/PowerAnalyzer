#include "board/Power.h"

#include "board/KeyLeds.h"
#include "board/Matrix.h"
#include "board/Pins.h"
#include "board/Sense.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"

namespace {

enum class St : uint8_t { Off, On, Going };

St               s_st;
Power::Host      s_host = Power::Host::None;
bool             s_held;
uint32_t         s_downAt, s_goAt, s_onAt;
volatile uint8_t s_notice;
uint32_t         s_ledRgb = 0xFFFFFFFFu;
KeyLeds::Mode    s_ledMode;
bool             s_keysDark = true;

PA_COLD_DATA const char *const kSt[]   = {"off", "on", "going down"};
PA_COLD_DATA const char *const kHost[] = {"none", "good", "going down", "fault"};

constexpr uint32_t scale(uint32_t rgb)   /* full colour to the POWER LED level */
{
    return (((rgb >> 16 & 0xFFu) * CFG_PWR_LED_BRIGHT / 255u) << 16) |
           (((rgb >> 8 & 0xFFu) * CFG_PWR_LED_BRIGHT / 255u) << 8) | ((rgb & 0xFFu) * CFG_PWR_LED_BRIGHT / 255u);
}

void switchOff()
{
    Pins::setPowerHold(false);
    s_st   = St::Off;
    s_host = Power::Host::None;
}

void led()
{
    const Sense::Input in = Sense::input();
    uint32_t           rgb;
    KeyLeds::Mode      mode = KeyLeds::Steady;
    if (!Sense::running() || in == Sense::Input::None) {
        rgb = 0u;
    } else if (in == Sense::Input::Bad) {
        rgb = 0xFF0000u;
    } else if (s_st != St::Off && s_host == Power::Host::Good && in == Sense::Input::Good) {
        rgb = 0x00FF00u;
    } else if (in == Sense::Input::Usb5V) {
        rgb = 0xFFB000u;
        if (s_st != St::Off && msSince(s_onAt) >= CFG_PD_TIMEOUT_MS) {
            mode = KeyLeds::Pulse;   /* on, and still 5 V: the PD contract failed */
        }
    } else {
        rgb  = 0x0000FFu;
        mode = s_st == St::Off ? KeyLeds::Steady : KeyLeds::Pulse;   /* on, waiting for the H417 */
    }
    if (rgb != s_ledRgb || mode != s_ledMode) {
        s_ledRgb  = rgb;
        s_ledMode = mode;
        KeyLeds::set(KeyLeds::kPower, scale(rgb), mode);
    }
    const bool dark = s_host != Power::Host::Good;
    if (dark != s_keysDark) {
        s_keysDark = dark;
        KeyLeds::dark(dark);
    }
}

}  // namespace

PA_COLD Ladder::Status Power::begin()
{
    s_st   = Pins::powerHold() ? St::On : St::Off;   /* a watchdog or software reset keeps the instrument on */
    s_onAt = millis();
    KeyLeds::dark(true);
    return Ladder::OK;
}

PA_COLD Ladder::Status Power::verify(char *detail, size_t n)
{
    Fmt::format(detail, n, "%s, force off %u ms, ack %u ms", kSt[(uint8_t)s_st], (unsigned)CFG_PWR_FORCE_OFF_MS,
                (unsigned)CFG_PWR_ACK_MS);
    return Ladder::OK;
}

void Power::key(uint8_t kind, uint32_t ms)
{
    if (kind == Matrix::Down) {
        s_held   = true;
        s_downAt = ms;
        return;
    }
    if (kind != Matrix::Up || !s_held) {
        return;
    }
    s_held = false;
    if (msSince(s_downAt) >= CFG_PWR_FORCE_OFF_MS) {
        s_notice = 3u;   /* release after the long press */
        return;          /* already switched off while held */
    }
    s_notice = 1u;       /* short press */
    if (s_st == St::Off) {
        const Sense::Input in = Sense::input();
        if (in == Sense::Input::Good || in == Sense::Input::Usb5V) {
            Pins::setPowerHold(true);
            s_st   = St::On;
            s_onAt = ms;
        }
    } else if (s_st == St::On) {
        s_st   = St::Going;
        s_goAt = ms;
    }
}

void Power::host(Host s)
{
    s_host = s;
    if (s == Host::GoingDown && s_st == St::Going) {
        switchOff();
    }
}

bool    Power::on() { return s_st != St::Off; }
uint8_t Power::takeNotice()
{
    const uint8_t k = s_notice;
    s_notice        = 0u;
    return k;
}

void Power::task()
{
    if (s_held && s_st != St::Off && msSince(s_downAt) >= CFG_PWR_FORCE_OFF_MS) {
        switchOff();
        s_notice = 2u;
    }
    if (s_st == St::Going && msSince(s_goAt) >= CFG_PWR_ACK_MS) {
        switchOff();
    }
    led();
}

PA_COLD static void cmdPower(uint8_t, char **)
{
    Debug::printf("  %s  host %s  PWR_HOLD %s  in %lu mV  out %lu mV  LED %06lx m%u  key LEDs %s\r\n",
                  kSt[(uint8_t)s_st], kHost[(uint8_t)s_host], Pins::powerHold() ? "high" : "low",
                  (unsigned long)Sense::inMv(), (unsigned long)Sense::outMv(), (unsigned long)s_ledRgb,
                  (unsigned)s_ledMode, s_keysDark ? "dark" : "on");
}

PA_COLD_DATA const Console::Cmd Power::cmds[] = {
    {"power", "POWER state, host state, PWR_HOLD, LED", cmdPower},
};
const uint8_t Power::kCmdCount = sizeof(Power::cmds) / sizeof(Power::cmds[0]);
