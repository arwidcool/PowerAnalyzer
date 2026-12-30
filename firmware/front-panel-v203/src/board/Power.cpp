#include "board/Power.h"

#include <string.h>

#include "board/Backlight.h"
#include "board/KeyLeds.h"
#include "board/Link.h"
#include "board/Matrix.h"
#include "board/Pins.h"
#include "board/Rtc.h"
#include "board/Sense.h"
#include "boot_map.h"
#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"
#include "resume_rule.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"
#include "system/Hal.h"

namespace {

enum class St : uint8_t { Off, On, Going };

St               s_st;
Power::Host      s_host = Power::Host::None;
uint32_t         s_goAt, s_onAt;
volatile uint8_t s_notice;
uint32_t         s_ledRgb = 0xFFFFFFFFu;
KeyLeds::Mode    s_ledMode;
bool             s_keysDark = true;
bool             s_deciding;     /* after a reset: was this cut announced? */
bool             s_cameBack;     /* on by the mark */
uint8_t          s_resumeAns;    /* the last answer to RESUME */
uint32_t         s_beginMs;
uint32_t         s_inTop, s_inLow;   /* highest input since power-on, lowest since the last switch-on */

PA_COLD_DATA const char *const kSt[]   = {"off", "on", "going down"};
PA_COLD_DATA const char *const kHost[] = {"none", "good", "going down", "fault"};

/* The marks live in BKP DATAR4 to DATAR10. RESUME comes from the link's interrupt: read, change and write with interrupts off. */
struct Marks {
    ResumeRule::Nv v;
    uint32_t       irq;
    Marks() : irq(Hal::irqDisable())
    {
        v = {{BKP->DATAR4, BKP->DATAR5, BKP->DATAR6, BKP->DATAR7, BKP->DATAR8, BKP->DATAR9, BKP->DATAR10}};
    }
    ~Marks()
    {
        BKP->DATAR8  = v.r[4];   /* the start is counted before the mark goes */
        BKP->DATAR9  = v.r[5];
        BKP->DATAR10 = v.r[6];
        if (v.r[0] == 0u) {
            BKP->DATAR4 = 0u;
        }
        BKP->DATAR5 = v.r[1];
        BKP->DATAR6 = v.r[2];
        BKP->DATAR7 = v.r[3];
        BKP->DATAR4 = v.r[0];
        Hal::irqRestore(irq);
    }
};

void switchOff()
{
    {
        Marks m;
        ResumeRule::forget(m.v);   /* off is off */
    }
    Pins::setPowerHold(false);
    s_st   = St::Off;
    s_host = Power::Host::None;
    Backlight::set(0u);   /* LCD_LEDA is on +5V, which stays up in standby */
}

void led()
{
    const Sense::Input in = Sense::input();
    uint32_t           rgb;
    KeyLeds::Mode      mode = KeyLeds::Steady;
    if (!Sense::running() || in == Sense::Input::None) {
        rgb = 0u;
    } else if (Link::programming()) {
        rgb = 0xE000FFu;    /* purple: 0x80 of red is 17 % light after the colour curve and looked blue (owner 12-30). Steady: the light keeps it while this board is in its own loader */
    } else if (in == Sense::Input::Bad) {
        rgb = 0xFF0000u;
    } else if (s_st == St::Off && !(s_deciding && BKP->DATAR4 != 0u)) {
        rgb  = 0x00FF00u;   /* ready to press: slow green pulse, on 24 V and on USB-C (owner 12-30) */
        mode = KeyLeds::SlowPulse;
    } else if ((s_host == Power::Host::Good && in == Sense::Input::Good) || s_st != St::On || msSince(s_onAt) < CFG_PD_TIMEOUT_MS) {
        rgb = 0x00FF00u;    /* on, or starting: green all through, a USB-C charger's restart too (owner 12-30) */
    } else {
        rgb  = in == Sense::Input::Usb5V ? 0xFFB000u : 0x0000FFu;   /* it did not start: still 5 V, or no word from the H417 */
        mode = KeyLeds::Pulse;
    }
    if (rgb != s_ledRgb || mode != s_ledMode) {
        s_ledRgb  = rgb;
        s_ledMode = mode;
        KeyLeds::set(KeyLeds::kPower, rgb, mode);   /* full colour: KeyLeds applies the curve and CFG_PWR_LED_BRIGHT */
    }
    const bool dark = s_st == St::Off || s_host != Power::Host::Good;   /* off is dark, whatever a late STATE says */
    if (dark != s_keysDark) {
        s_keysDark = dark;
        KeyLeds::dark(dark);
    }
}

/* Once after every reset, until the clock and the input are known: about 0.1 s. */
void decide()
{
    const bool input = Sense::input() == Sense::Input::Usb5V || Sense::input() == Sense::Input::Good;
    const ResumeRule::Clock c = Rtc::running() ? ResumeRule::Running
                                : msSince(s_beginMs) < CFG_RESUME_CLOCK_MS ? ResumeRule::Starting : ResumeRule::Dead;
    ResumeRule::Decision d;
    {
        Marks m;
        d = s_st != St::Off ? (ResumeRule::forget(m.v), ResumeRule::StayOff)
                            : ResumeRule::decide(m.v, Hal::resetCause() == Hal::Reset::PowerOn, c, Rtc::epoch(), input);
    }
    if (d == ResumeRule::Wait) {
        return;
    }
    s_deciding = false;
    if (d == ResumeRule::SwitchOn) {
        s_cameBack = true;
        (void)Power::press(millis());
        Debug::line("POWER", "on again after a USB-C reset");
    }
}

}  // namespace

/* boot_map.h, Trial: the H417 says STATE 1 once it has found this firmware good. */
static void trial()
{
    const uint32_t v = BKP->DATAR3 & 0xFFFFu;
    if ((v & 0xFC00u) != 0xC000u) {
        return;
    }
    if (s_host == Power::Host::Good) {
        BKP->DATAR3 = (uint16_t)BOOT_TRIAL_OK;
        Debug::line("FW   ", "good, trial over");
    } else if ((v & 0xFF00u) == BOOT_TRIAL_NEW && s_st == St::On && !Link::up() && msSince(s_beginMs) >= BOOT_TRIAL_LINK_MS) {
        Debug::line("FW   ", "no word from the H417: back to the loader");
        Hal::rebootToLoader();
    }
}

PA_COLD Ladder::Status Power::begin()
{
    s_beginMs  = millis();
    s_deciding = true;
    s_st   = Pins::powerHold() ? St::On : St::Off;   /* a watchdog or software reset keeps the instrument on */
    s_onAt = millis();
    KeyLeds::dark(true);
    return Ladder::OK;
}

PA_COLD Ladder::Status Power::verify(char *detail, size_t n)
{
    Fmt::format(detail, n, "%s, ack %u ms", kSt[(uint8_t)s_st], (unsigned)CFG_PWR_ACK_MS);
    return Ladder::OK;
}

/* The key works the moment it is down (owner 12-27: "need to hold some buttons too long"). On, it switches off once the H417
 * says it is ready, or after CFG_PWR_ACK_MS: a hung H417 needs no long press. */
void Power::key(uint8_t kind, uint32_t ms)
{
    if (kind == Matrix::Down && !Link::programming()) {
        press(ms);
    }
}

/* One short press: off -> on when the input can carry it, on -> going down (the H417 acks, or the ack time ends).
   The POWER key and the console `power on|off` both come here. Returns false when the input cannot switch on. */
bool Power::press(uint32_t ms)
{
    if (s_st == St::Off) {
        const Sense::Input in = Sense::input();
        if (in != Sense::Input::Good && in != Sense::Input::Usb5V) {
            return false;
        }
        s_inLow = Sense::inMv();
        Pins::setPowerHold(true);
        s_st     = St::On;
        s_onAt   = ms;
        s_notice = 1u;
        Link::replay();   /* an H417 that never went down (bench supply) sends its state and backlight again */
    } else if (s_st == St::On) {
        s_st     = St::Going;
        s_goAt   = ms;
        s_notice = 4u;   /* the H417 saves, switches its output off and answers STATE 2 */
    }
    return true;
}

void Power::host(Host s)
{
    s_host = s;
    if (s == Host::GoingDown && s_st == St::Going) {
        switchOff();
    }
}

bool    Power::on() { return s_st != St::Off; }

uint8_t Power::resume(uint8_t op)
{
    Marks m;
    s_deciding  = false;   /* the H417 talks: the start is over */
    s_resumeAns = ResumeRule::arm(m.v, op, s_st == St::On, Rtc::running(), Rtc::epoch());
    return s_resumeAns;
}

uint8_t Power::takeNotice()
{
    const uint8_t k = s_notice;
    s_notice        = 0u;
    return k;
}

void Power::task()
{
    if (Sense::running()) {
        const uint32_t mv = Sense::inMv();
        s_inTop           = mv > s_inTop ? mv : s_inTop;
        s_inLow           = mv < s_inLow ? mv : s_inLow;
    }
    if (s_deciding) {
        decide();
    } else if (BKP->DATAR4 != 0u) {
        Marks m;
        (void)ResumeRule::expire(m.v, Rtc::running(), Rtc::epoch());
    }
    if (s_st == St::Going && msSince(s_goAt) >= CFG_PWR_ACK_MS) {
        switchOff();
    }
    trial();
    led();
}

PA_COLD static void cmdPower(uint8_t argc, char **argv)
{
    if (argc >= 2) {
        const bool want = !strcmp(argv[1], "on");
        if (!want && strcmp(argv[1], "off")) {
            Debug::printf("  power on | power off\r\n");
            return;
        }
        if (want == (s_st != St::Off)) {
            Debug::printf("  already %s\r\n", kSt[(uint8_t)s_st]);
            return;
        }
        if (!Power::press(millis())) {
            Debug::printf("  refused: input %lu mV not good\r\n", (unsigned long)Sense::inMv());
            return;
        }
    }
    Debug::printf("  %s  host %s  PWR_HOLD %s  in %lu mV  out %lu mV  LED %06lx m%u  key LEDs %s\r\n",
                  kSt[(uint8_t)s_st], kHost[(uint8_t)s_host], Pins::powerHold() ? "high" : "low",
                  (unsigned long)Sense::inMv(), (unsigned long)Sense::outMv(), (unsigned long)s_ledRgb,
                  (unsigned)s_ledMode, s_keysDark ? "dark" : "on");
    Debug::printf("  input: highest %lu mV, lowest since on %lu mV\r\n", (unsigned long)s_inTop, (unsigned long)s_inLow);
    Debug::printf("  USB-C reset: %s, asked %u, starts in a row %u\r\n", s_cameBack ? "came back" : BKP->DATAR4 != 0u ? "marked" : "none",
                  (unsigned)s_resumeAns, (unsigned)(BKP->DATAR10 & 0xFFu));
}

PA_COLD_DATA const Console::Cmd Power::cmds[] = {
    {"power", "POWER state; power on|off = a short POWER press", cmdPower},
};
const uint8_t Power::kCmdCount = sizeof(Power::cmds) / sizeof(Power::cmds[0]);
