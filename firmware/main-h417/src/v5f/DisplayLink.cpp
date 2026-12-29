#include "v5f/DisplayLink.h"

#include <stdlib.h>
#include <string.h>

#include "board/ChargePump.h"
#include "board/OutCurrent.h"
#include "board/Ovp.h"
#include "board/PanelLink.h"
#include "board/Protect.h"
#include "board/ProtectLogic.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "board/Setpoints.h"
#include "board/SourceEnable.h"
#include "board/ZeroSweep.h"
#include "display/FontPack.h"
#include "display/Shot.h"
#include "net/Services.h"
#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "system/DbgUart_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"

#include "board_config.h"
#include "board_faults.h"
#include "shared_ui.hpp"
#include "board/Ads1115.h"
#include "pa_cold.h"

static_assert(CFG_SHOT_CHUNK > 0u && CFG_SHOT_CHUNK <= 0xFFFFu, "one DMA piece: CNTR is 16-bit");

namespace {

enum class Shoot : uint8_t { Idle, Hold, Send, Release };

uint32_t s_seq;            /* last request posted */
bool     s_waiting;        /* a request not answered yet */
uint8_t  s_kind;
uint32_t s_postAt;
bool     s_quiet;          /* the request came from 'shot': no console line for it */

Shoot    s_shoot = Shoot::Idle;
uint32_t s_beat, s_beatAt;
bool     s_lostRaised, s_fontsRaised;
enum class Jingle : uint8_t { Off, Wait, Due, Play };
Jingle   s_jingle;         /* the intro's, once per power-on */
uint32_t s_introAt;        /* its first frame seen */
uint8_t  s_introKeys;      /* the key count then */
uint32_t s_teT0, s_teN0, s_teMilliHz;

/* 'shot' over the console UART: USART7 TX DMA (DMA1 ch1) straight from V3F's frame buffer in shared SRAM. */
bool uClaim() { return DbgUart::claim(); }
bool uSend(const uint8_t *p, uint32_t n) { return DbgUart::rawSend(p, n); }
bool uIdle() { return DbgUart::rawIdle(); }
void uRelease() { DbgUart::release(); }
const Shot::Transport kUart = {uClaim, uSend, uIdle, uRelease};
/* 'shot net': to the console connection on the cable */
PA_COLD bool nYes() { return true; }
PA_COLD void nEnd() {}
const Shot::Transport kNet = {nYes, Services::textAll, nYes, nEnd};
constexpr uint32_t kNetChunk = CFG_ETH_TCP_BUF / 4u;
bool s_shotNet;

PA_COLD bool post(uint8_t kind, uint8_t arg, const char *name, bool quiet)
{
    if (s_waiting) {
        return false;
    }
    SharedReq &r = g_mailbox.req;
    r.kind       = kind;
    r.arg        = arg;
    uint8_t i    = 0;
    for (; name != nullptr && name[i] != '\0' && i < sizeof(r.arg_s) - 1u; i++) {
        r.arg_s[i] = name[i];
    }
    r.arg_s[i] = '\0';
    mboxFence();
    r.seq     = ++s_seq;   /* V3F acts on a new seq: the fields above are visible before it */
    s_kind    = kind;
    s_waiting = true;
    s_quiet   = quiet;
    s_postAt  = millis();
    return true;
}

uint32_t s_liveAt;   /* last publish() */

const char *ackName(uint8_t a)
{
    switch (a) {
    case Mbox::kAckOk:      return "done";
    case Mbox::kAckUnknown: return "unknown";
    case Mbox::kAckBusy:    return "busy, try again";
    case Mbox::kAckNoPanel: return "panel not ready";
    default:                return "?";
    }
}

PA_COLD void answered(uint32_t now)
{
    if (g_mailbox.disp.ack_seq != s_seq) {
        if (now - s_postAt > CFG_REQ_TIMEOUT_MS) {
            s_waiting = false;
            if (s_shoot != Shoot::Idle) {
                s_shoot = Shoot::Idle;
            }
            Debug::printf("  display: no answer from V3F\r\n");
        }
        return;
    }
    mboxFence();
    const uint8_t ack = g_mailbox.disp.ack;
    s_waiting         = false;
    if (s_shoot == Shoot::Hold && s_kind == Mbox::kReqHold) {
        if (ack == Mbox::kAckOk) {
            const SharedDisp &d = g_mailbox.disp;
            if (Shot::start(s_shotNet ? kNet : kUart, reinterpret_cast<const uint8_t *>((uintptr_t)d.fb_addr), d.fb_bytes, d.fb_w, d.fb_h,
                            "RGB565", s_shotNet ? kNetChunk : (uint32_t)CFG_SHOT_CHUNK)) {
                Debug::printf("  shot %ux%u RGB565 %lu B\r\n", (unsigned)d.fb_w, (unsigned)d.fb_h,
                              (unsigned long)d.fb_bytes);
                s_shoot = Shoot::Send;
            } else {
                Debug::printf("  shot refused\r\n");
                s_shoot = Shoot::Release;
            }
        } else if (ack == Mbox::kAckBusy) {
            post(Mbox::kReqHold, 1u, nullptr, true);   /* V3F is flushing: ask again */
        } else {
            s_shoot = Shoot::Idle;
        }
        return;
    }
    if (!s_quiet) {
        Debug::printf("  display: %s\r\n", ackName(ack));
    }
}

/* The answer to the request, if V3F gave it. */
void answer(uint32_t now)
{
    if (!s_waiting) {
        return;
    }
    if (g_mailbox.disp.ack_seq != s_seq && now - s_postAt <= CFG_REQ_TIMEOUT_MS) {
        return;
    }
    answered(now);
}

void shoot()
{
    if (s_shoot == Shoot::Send && !Shot::active()) {
        s_shoot = Shoot::Release;
    }
    if (s_shoot == Shoot::Release && post(Mbox::kReqHold, 0u, nullptr, true)) {
        s_shoot = Shoot::Idle;
    }
}

PA_COLD_SEC void publish()   /* every CFG_LIVE_PERIOD_MS, 60 a second */
{
    uint32_t flags = 0u, mv = 0u, ua = 0u, vin = 0u;
    const bool sweep = ZeroSweep::running();   /* the LDO is on for the zero, the posts are not connected: shown as off, 0 V */
    if (SourceEnable::lmrOn() && !sweep) flags |= Mbox::kLmrOn;
    if (SourceEnable::cosOn() && !sweep) flags |= Mbox::kCosOn;
    if (Relay::k1Closed()) flags |= Mbox::kK1;
    if (Setpoints::isetArmed()) flags |= Mbox::kIsetArm;
    if (Ovp::outMv(mv, CFG_LIVE_MAX_AGE_MS)) flags |= Mbox::kOutValid;
    if (sweep) mv = 0u;
    uint16_t nano = 0u;
    if (OutCurrent::showUa(ua, nano, CFG_LIVE_MAX_AGE_MS)) flags |= Mbox::kCurValid;
    if (Protect::vinMv(vin, CFG_LIVE_MAX_AGE_MS)) flags |= Mbox::kVinValid;
    if (Protect::powerLimited()) flags |= Mbox::kPwrLim;
    const ChargePump::Range r    = ChargePump::rangeNow();
    const bool              autoR = r == ChargePump::Range::Auto;
    uint8_t                 range = (uint8_t)r;
    if (autoR) {
        static const ChargePump::Range kR[3] = {ChargePump::Range::Low, ChargePump::Range::Mid, ChargePump::Range::High};
        range = (uint8_t)kR[OutCurrent::range()];   /* the range in force, by Cal::Rng */
    }
    const uint64_t faults = Fault::live();

    SharedLive    &l   = g_mailbox.live;
    const uint32_t seq = l.seq | 1u;   /* odd: writing */
    l.seq              = seq;
    mboxFence();
    l.flags      = flags;
    l.out_mv     = mv;
    l.out_ua     = ua;
    l.set_mv     = sweep ? 0u : Ovp::targetMv();
    l.lim_ma     = ProtectLogic::maForIsetCode(Setpoints::isetCode());
    l.vin_mv     = vin;
    l.faults_lo  = (uint32_t)faults;
    l.faults_hi  = (uint32_t)(faults >> 32);
    /* range, range_auto and out_frac in one full word: no byte or half-word writes to shared SRAM at 60 a second (DATA/DUAL_CORE.md) */
    *reinterpret_cast<volatile uint32_t *>(&l.range) = (uint32_t)range | (autoR ? 0x100u : 0u) | ((uint32_t)nano << 16);
    mboxFence();
    l.seq = seq + 1u;                  /* even: done */
}

/* The intro's jingle: with its first frame. A key or the output ends the intro (v3f/Panel): the jingle ends with it. The
 * front panel has no stop command, a new sound takes its place: the shortest, lowest tone. */
PA_COLD void jingleStep(uint32_t now)   /* during the intro */
{
    const SharedDisp &d = g_mailbox.disp;
    if (s_jingle == Jingle::Wait) {
        if (d.live != 0u) {
            s_jingle = Jingle::Off;   /* home already: no intro on the card */
        } else if (d.play_frames != 0u) {
            s_jingle  = Jingle::Due;
            s_introAt = now;
            s_introKeys = g_mailbox.keys.wr;
        }
        return;
    }
    if (d.live != 0u) {
        const bool cut = g_mailbox.keys.wr != s_introKeys || (g_mailbox.live.flags & Mbox::kCosOn) != 0u;
        if (s_jingle == Jingle::Play && cut) {
            PanelLink::sound(0u, CFG_INTRO_CUT_HZ, CFG_INTRO_CUT_MS);
        }
        s_jingle = Jingle::Off;
        return;
    }
    if (s_jingle == Jingle::Play) {
        return;
    }
    if (PanelLink::up()) {
        PanelLink::sound(1u, CFG_INTRO_JINGLE, 0u);
        s_jingle = Jingle::Play;
        Debug::printf("  intro: jingle %lu ms after its first frame\r\n", (unsigned long)(now - s_introAt));
    } else if (now - s_introAt > CFG_INTRO_LATE_MS) {
        s_jingle = Jingle::Off;
        Debug::printf("  intro: no jingle, the front panel link is down\r\n");
    }
}

void jingle(uint32_t now)
{
    if (s_jingle == Jingle::Off) {
        return;
    }
    jingleStep(now);
}

PA_COLD void lost(uint32_t beat)
{
    s_lostRaised = true;
    Fault::raise(FAULT_V3F_LOST, (uint16_t)beat, faultRuntimeSeverity(FAULT_V3F_LOST));
}

PA_COLD void noFonts(uint8_t f)
{
    s_fontsRaised = true;
    Fault::raise(FAULT_FONTS, f, faultRuntimeSeverity(FAULT_FONTS));
    Debug::line("LCD  ", "no fonts: %s. Display shows the fault colour", FontPack::statusName((FontPack::Status)f));
}

/* V3F beat and font load: faults, raised once each. */
void watch(uint32_t now)
{
    const SharedDisp &d = g_mailbox.disp;
    const uint32_t    b = d.beat;
    if (d.magic == CFG_MBOX_MAGIC && b != s_beat) {
        s_beat   = b;
        s_beatAt = now;
    } else if (!s_lostRaised && now - s_beatAt > CFG_V3F_LOST_MS) {
        lost(b);
    }
    const uint8_t f = d.fonts;
    if (!s_fontsRaised && f != (uint8_t)FontPack::Status::None && f != (uint8_t)FontPack::Status::Ok) {
        noFonts(f);
    }
    const uint32_t te = g_mailbox.te;
    if (now - s_teT0 >= CFG_LCD_TE_RATE_MS) {
        s_teMilliHz = (te - s_teN0) * 1000000u / (now - s_teT0);
        s_teN0      = te;
        s_teT0      = now;
    }
}

/* "demo" or "demo.pav" to "DEMO    PAV" */
PA_COLD bool clipName(const char *s, char out[12])
{
    uint8_t i = 0;
    for (; s[i] != '\0' && s[i] != '.' && i < 8u; i++) {
        out[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    }
    if (i == 0u || (s[i] != '\0' && strcmp(s + i, ".pav") != 0 && strcmp(s + i, ".PAV") != 0)) {
        return false;
    }
    for (; i < 8u; i++) {
        out[i] = ' ';
    }
    memcpy(out + 8, "PAV", 4);
    return true;
}

PA_COLD void printPlay()
{
    static PA_COLD_DATA const char *const kPlay[] = {"off", "opening", "playing", "picture shown", "no card", "no such file",
                                        "not a clip for this panel", "in too many pieces on the card", "read error", "file damaged on the card", "done"};   /* Play::State */
    const SharedDisp &d = g_mailbox.disp;
    if (d.play != 0u) {
        Debug::printf("  clip: %s, %lu frames, %u.%02u fps, %u late, %u torn, SD %u MHz\r\n", d.play < sizeof(kPlay) / sizeof(kPlay[0]) ? kPlay[d.play] : "?",
                      (unsigned long)d.play_frames, (unsigned)(d.play_fps100 / 100u), (unsigned)(d.play_fps100 % 100u),
                      (unsigned)d.play_late, (unsigned)d.play_torn, (unsigned)d.sd_mhz);
    }
}

PA_COLD void cmdLcd(uint8_t argc, char **argv)
{
    const SharedDisp &d   = g_mailbox.disp;
    const char       *sub = argc > 1 ? argv[1] : "";
    if (strcmp(sub, "list") == 0) {
        const char *s = reinterpret_cast<const char *>((uintptr_t)d.screens);
        Debug::printf("  %s\r\n", s ? s : "(display core not up)");
        return;
    }
    if (strcmp(sub, "te") == 0) {
        static uint32_t s_n, s_ms;
        const uint32_t  n = d.flushes, now = millis(), ms = now - s_ms;
        Debug::printf("  TE %lu edges, %lu.%03lu Hz, %lu spikes\r\n", (unsigned long)g_mailbox.te,
                      (unsigned long)(s_teMilliHz / 1000u), (unsigned long)(s_teMilliHz % 1000u), (unsigned long)Ads1115::teSpikes());
        Debug::printf("  %lu frames in %lu ms\r\n", (unsigned long)(n - s_n), (unsigned long)ms);   /* since the last 'lcd te' */
        s_n  = n;
        s_ms = now;
        if (d.magic == CFG_MBOX_MAGIC && d.ui != 0u) {
            const volatile UiShare::DispStat &f = reinterpret_cast<const SharedUi *>((uintptr_t)d.ui)->disp;
            Debug::printf("  refresh %lu us, longest frame %lu us, %lu torn, %lu odd edges\r\n", (unsigned long)f.scanUs, (unsigned long)f.worstUs,
                          (unsigned long)f.torn, (unsigned long)f.teOdd);
        }
        return;
    }
    bool posted;
    if (strcmp(sub, "init") == 0) {
        posted = post(Mbox::kReqInit, 0u, nullptr, false);
    } else if (strcmp(sub, "screen") == 0 && argc > 2) {
        if (Shot::active()) {
            Debug::printf("  busy: shot running\r\n");
            return;
        }
        posted = post(Mbox::kReqScreen, 0u, argv[2], false);
    } else if (strcmp(sub, "play") == 0 && argc > 2) {
        char n[12];
        if (!clipName(argv[2], n)) {
            Debug::printf("  name: 8 characters at most\r\n");
            return;
        }
        posted = post(Mbox::kReqPlay, argc > 3 && strcmp(argv[3], "once") == 0 ? 0u : 1u, n, false);
    } else if (strcmp(sub, "bl") == 0 && argc > 2) {
        const long v = strtol(argv[2], nullptr, 10);
        if (v < 0 || v > 100) {
            Debug::printf("  usage: lcd bl <0-100>\r\n");
            return;
        }
        posted = post(Mbox::kReqBl, (uint8_t)v, nullptr, false);
    } else if (sub[0] != '\0') {
        Debug::printf("  usage: lcd [init|list|screen <name>|play <clip> [once]|bl <0-100>|te]\r\n");
        return;
    } else {
        char screen[sizeof(d.screen)];
        for (uint8_t i = 0; i < sizeof(screen); i++) {
            screen[i] = d.screen[i];
        }
        screen[sizeof(screen) - 1u] = '\0';
        static PA_COLD_DATA const char *const kPanel[] = {"off", "init", "ready", "busy"};   /* Ili9488::State */
        Debug::printf("  V3F %s  panel %s  screen %s%s  flushes %lu  TE %lu\r\n",
                      d.magic == CFG_MBOX_MAGIC ? "up" : "DOWN", d.panel < 4u ? kPanel[d.panel] : "?", screen,
                      d.held ? " (held)" : "", (unsigned long)d.flushes, (unsigned long)g_mailbox.te);
        printPlay();
        return;
    }
    if (!posted) {
        Debug::printf("  busy: last request not answered\r\n");
    }
}

PA_COLD void cmdShot(uint8_t argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "stop") == 0) {
        Shot::cancel();
        s_shoot = s_shoot == Shoot::Idle ? Shoot::Idle : Shoot::Release;
        Debug::printf("  shot stopped\r\n");
        return;
    }
    if (s_shoot != Shoot::Idle) {
        Debug::printf("  shot %s  %lu of %lu B\r\n", Shot::stateName(), (unsigned long)Shot::sent(),
                      (unsigned long)g_mailbox.disp.fb_bytes);
        return;
    }
    if (g_mailbox.disp.magic != CFG_MBOX_MAGIC || g_mailbox.disp.fb_bytes == 0u) {
        Debug::printf("  display core not up\r\n");
        return;
    }
    s_shotNet = argc > 1 && strcmp(argv[1], "net") == 0;
    if (!post(Mbox::kReqHold, 1u, nullptr, true)) {
        Debug::printf("  busy: last request not answered\r\n");
        return;
    }
    s_shoot = Shoot::Hold;
}

/* KB/s of 512 B blocks in us, in 32 bits */
PA_COLD uint32_t kbps(uint32_t blk, uint32_t us) { return us < 1000u ? 0u : blk * 512u / (us / 1000u); }

PA_COLD void printSdTest(const SdTestRes &t)
{
    static PA_COLD_DATA const char *const kT[] = {"not run", "running", "done", "card not ready", "stopped, a transfer failed"};
    Debug::printf("  test %s at %lu MHz, %lu errors\r\n", t.state < 5u ? kT[t.state] : "?", (unsigned long)t.mhz, (unsigned long)t.errors);
    Debug::printf("  read  %lu blocks  %lu kB/s  longest %lu us\r\n", (unsigned long)t.rdBlk, (unsigned long)kbps(t.rdBlk, t.rdUs),
                  (unsigned long)t.rdWorst);
    Debug::printf("  write %lu blocks  %lu kB/s  longest %lu us  %lu wrong  %lu not restored\r\n", (unsigned long)t.wrBlk,
                  (unsigned long)kbps(t.wrBlk, t.wrUs), (unsigned long)t.wrWorst, (unsigned long)t.bad, (unsigned long)t.notBack);
}

PA_COLD void cmdFonts(uint8_t argc, char **argv)
{
    const SharedDisp &d = g_mailbox.disp;
    if (argc > 1 && strcmp(argv[1], "test") == 0) {
        Debug::printf("  %s\r\n", post(Mbox::kReqSdTest, 0u, nullptr, false) ? "test started, result: fonts" : "busy");
        return;
    }
    if (d.sd_test != 0u) {
        printSdTest(*reinterpret_cast<const SdTestRes *>((uintptr_t)d.sd_test));
    }
    static PA_COLD_DATA const char *const kSd[] = {"off", "init", "ready", "reading", "no card", "failed"};   /* SdCard::State */
    Debug::printf("  SD %s  errors %u  volume %lu blocks\r\n", d.sd < 6u ? kSd[d.sd] : "?", (unsigned)d.sd_errors,
                  (unsigned long)d.sd_blocks);
    Debug::printf("  FONTS.BIN %s  %lu B\r\n", FontPack::statusName((FontPack::Status)d.fonts),
                  (unsigned long)d.fonts_bytes);
    if (d.sd_io != 0u) {
        static PA_COLD_DATA const char *const kOp[] = {"none", "stat", "read", "create", "append", "remove", "move", "mkdir", "rmdir"};
        static PA_COLD_DATA const char *const kRes[] = {"busy", "ok", "not found", "no volume", "full", "transfer failed", "refused", "no card", "cancelled"};
        const SharedSdIo &w = *reinterpret_cast<const SharedSdIo *>((uintptr_t)d.sd_io);
        Debug::printf("  web files: %lu done  %lu failed  %lu transfer errors  %lu not started\r\n", (unsigned long)w.ops,
                      (unsigned long)w.fails, (unsigned long)w.ioErrors, (unsigned long)w.refused);
        if (w.fails != 0u) {
            char nm[12];
            for (uint8_t i = 0; i < 11u; i++) {
                nm[i] = w.failName[i];
            }
            nm[11] = '\0';
            Debug::printf("  last failed: %s %s: %s  block %lu  card %s%s\r\n", w.failOp < 9u ? kOp[w.failOp] : "?", nm,
                          w.failRes < 9u ? kRes[w.failRes] : "?", (unsigned long)w.failLba, w.failCard < 6u ? kSd[w.failCard] : "?",
                          w.failMiss == 1u ? "  folder there on a second look" : w.failMiss == 2u ? "  folder not on the card" :
                          w.failMiss == 3u ? "  read back differs" : "");
        }
    }
    Debug::printf("  card lines %x", (unsigned)d.sd_lines);
    for (uint8_t i = 0; i < 4u; i++) {
        Debug::printf("  [%x %lx]", (unsigned)d.sd_fg[i], (unsigned long)d.sd_rsp[i]);
    }
    Debug::printf("\r\n");
}

}  // namespace

namespace DisplayLink {

PA_COLD bool request(uint8_t kind, uint8_t arg, const char *name) { return post(kind, arg, name, true); }

bool idle() { return !s_waiting; }

PA_COLD void begin()
{
    NVIC_EnableIRQ(EXTI15_8_IRQn);   /* TE (line 8) and RDY_AD share it: V5F's (board/Ads1115.cpp counts TE) */
    const uint32_t now = millis();
    s_beat   = g_mailbox.disp.beat;
    s_beatAt = now;
    s_teT0   = now;
    s_teN0   = g_mailbox.te;
    s_seq    = g_mailbox.req.seq;
    s_jingle = Hal::resetCause() == Hal::Reset::PowerOn ? Jingle::Wait : Jingle::Off;
}

void task()
{
    Shot::task();
    const uint32_t now = millis();
    answer(now);
    shoot();
    watch(now);
    jingle(now);
    if (now - s_liveAt >= CFG_LIVE_PERIOD_MS) {
        s_liveAt = now;
        publish();
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"lcd", "display: lcd [init|list|screen <name>|play <clip> [once]|bl <0-100>|te]", cmdLcd},
    {"shot", "frame to the PC: shot [net|stop]", cmdShot},
    {"fonts", "SD card and FONTS.BIN state", cmdFonts},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace DisplayLink
