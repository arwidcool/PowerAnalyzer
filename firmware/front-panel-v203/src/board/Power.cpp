#include "board/Power.h"

#include <string.h>

#include "board/Backlight.h"
#include "board/KeyLeds.h"
#include "board/Link.h"
#include "board/Matrix.h"
#include "board/Pins.h"
#include "board/Rtc.h"
#include "board/Sense.h"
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
bool             s_held;
uint32_t         s_downAt, s_goAt, s_onAt;
volatile uint8_t s_notice;
uint32_t         s_ledRgb = 0xFFFFFFFFu;
KeyLeds::Mode    s_ledMode;
bool             s_keysDark = true;
bool             s_deciding;     /* after a reset: was this cut announced? */
bool             s_cameBack;     /* on by the mark */
uint8_t          s_resumeAns;    /* the last answer to RESUME */
uint32_t         s_beginMs;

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
        /* input good. Standby: slow green pulse, ready to press (owner 12-21). On, waiting for the H417: blue 2 s pulse */
        rgb  = s_st == St::Off ? 0x00FF00u : 0x0000FFu;
        mode = s_st == St::Off ? KeyLeds::SlowPulse : KeyLeds::Pulse;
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
    press(ms);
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
        Pins::setPowerHold(true);
        s_st   = St::On;
        s_onAt = ms;
        Link::replay();   /* an H417 that never went down (bench supply) sends its state and backlight again */
    } else if (s_st == St::On) {
        s_st   = St::Going;
        s_goAt = ms;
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
    if (s_deciding) {
        decide();
    } else if (BKP->DATAR4 != 0u) {
        Marks m;
        (void)ResumeRule::expire(m.v, Rtc::running(), Rtc::epoch());
    }
    if (s_held && s_st != St::Off && msSince(s_downAt) >= CFG_PWR_FORCE_OFF_MS) {
        switchOff();
        s_notice = 2u;
    }
    if (s_st == St::Going && msSince(s_goAt) >= CFG_PWR_ACK_MS) {
        switchOff();
    }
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
        s_notice = 1u;   /* the H417 hears it as a short POWER press */
    }
    Debug::printf("  %s  host %s  PWR_HOLD %s  in %lu mV  out %lu mV  LED %06lx m%u  key LEDs %s\r\n",
                  kSt[(uint8_t)s_st], kHost[(uint8_t)s_host], Pins::powerHold() ? "high" : "low",
                  (unsigned long)Sense::inMv(), (unsigned long)Sense::outMv(), (unsigned long)s_ledRgb,
                  (unsigned)s_ledMode, s_keysDark ? "dark" : "on");
    Debug::printf("  USB-C reset: %s, asked %u, starts in a row %u\r\n", s_cameBack ? "came back" : BKP->DATAR4 != 0u ? "marked" : "none",
                  (unsigned)s_resumeAns, (unsigned)(BKP->DATAR10 & 0xFFu));
}

PA_COLD_DATA const Console::Cmd Power::cmds[] = {
    {"power", "POWER state; power on|off = a short POWER press", cmdPower},
};
const uint8_t Power::kCmdCount = sizeof(Power::cmds) / sizeof(Power::cmds[0]);
