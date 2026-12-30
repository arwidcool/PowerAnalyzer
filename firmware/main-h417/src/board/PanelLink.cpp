#include "pa_irq.h"
#include "board/PanelLink.h"

#include <stdlib.h>
#include <string.h>

#include "pa_age.h"
#include "pa_cold.h"
#include "panel_crc.h"
#include "shared_mailbox.hpp"
#include "board/Relay.h"
#include "board/ScpiBoard.h"
#include "board/Settings.h"
#include "board/Store.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Dma2_h417.h"
#include "system/Fault.h"
#include "system/Fmt.h"
#include "v5f/DisplayLink.h"
#include "v5f/PanelUi.h"

#include "board_config.h"
#include "board_faults.h"
#include "board_pins.h"

static_assert((CFG_PANEL_RX_RING & (CFG_PANEL_RX_RING - 1u)) == 0u, "RX ring must be a power of 2");
static_assert(CFG_UART_BAUD_OK(CFG_PANEL_BAUD), "panel baud: BRR or error out of range at this HCLK");
static_assert(CFG_PANEL_UPD_DATA % 4u == 0u && 256u % CFG_PANEL_UPD_DATA == 0u, "DATA frames fill whole 256 B loader pages");
static_assert(CFG_PANEL_TX_MAX <= 251u, "the length byte and the frame size are 8 bits");
static_assert(CFG_PANEL_IMG_MAX % 512u == 0u, "V3F reads the file in whole card blocks");

namespace {

constexpr uint8_t kSof     = 0xA5u;
constexpr uint8_t kRxCh    = CFG_DMA2_PANEL_RX_CH;
constexpr uint8_t kTxCh    = CFG_DMA2_PANEL_TX_CH;
constexpr uint8_t kRingMsk = (uint8_t)(CFG_PANEL_RX_RING - 1u);

/* H417 to panel */
enum : uint8_t {
    THello = 1, TLed = 2, TBl = 3, TRtcSet = 4, TRtcGet = 5, TState = 6, TPing = 7,
    TUpdate = 8,                                                                 /* the panel answers 0x88 and resets into its loader */
    TTheme = 9, TLedBright = 0x0A, TBuzzer = 0x0B, TSound = 0x0C, TFan = 0x0D,   /* link v2 */
    TResume = 0x0E,   /* 0 forget, 1 our Hard Reset, 2 the charger's. An older panel ignores it: no answer, no reset */
};
/* panel to H417 */
enum : uint8_t { PHello = 0x81, PKey = 0x82, PEnc = 0x83, PPower = 0x84, PRtc = 0x85, PStatus = 0x86, PPong = 0x87, PUpdate = 0x88, PResume = 0x8E };
/* the panel's update loader (front-panel-v203/include/boot_map.h): same framing, answer = type | 0x80 */
enum : uint8_t { LReady = 0xC0, LStart = 0x41, LData = 0x42, LEnd = 0x43, LBoot = 0x44, LInfo = 0x45, LAns = 0x80 };
enum : uint8_t { StOk = 0, StSeq = 1, StBusy = 5, StNone = 0xFF /* ours: no answer */ };
/* what is waiting to be sent, in this order */
enum : uint16_t {
    WLed = 1, WBl = 2, WRtcSet = 4, WRtcGet = 8, WState = 16, WTheme = 32, WBright = 64, WBuzzer = 128, WFan = 256, WSound = 512,
    WResume = 1024,   /* before all of them */
};

enum class Link : uint8_t { Down = Mbox::kLinkDown, Hello = Mbox::kLinkHello, Up = Mbox::kLinkUp, Updating = Mbox::kLinkUpdating };

/* Panel update, in this order. File and Crc: the link runs as usual. Update to Boot: only update frames go out.
 * Hello: the new firmware has to say HELLO. */
enum class Upd : uint8_t { Off, File, Crc, Hello, Update, Ready, Info, Start, Data, Busy, End, Boot };

/* Saved in the EEPROM (Store, two copies), sent again on every panel HELLO. */
struct PSet {
    uint8_t  theme;     /* 0 to 11, CFG_PANEL_THEME_CUSTOM = the five fields below */
    uint8_t  fx;
    uint8_t  a[3], b[3];
    uint16_t periodMs;
    uint8_t  bright;
    uint8_t  volume;
    uint8_t  fan;       /* 0 to 100 %, CFG_PANEL_FAN_AUTO */
    uint8_t  volSet;    /* 0 = never set here: the panel keeps its own volume */
    uint8_t  bl;        /* screen backlight % + 1; 0 = never set: the panel's own default */
    uint8_t  pad;
};
static_assert(sizeof(PSet) == 16u, "the EEPROM slot holds 16 B + the 16 B header");

alignas(4) uint8_t s_rx[CFG_PANEL_RX_RING];
uint8_t           s_rd;                 /* ring read index */
alignas(4) uint8_t s_tx[CFG_PANEL_TX_MAX + 4u];   /* SOF, length, type + payload, CRC16 */
bool              s_txBusy;
volatile uint32_t s_uartErr;            /* framing, noise, overrun, counted by the interrupt */
uint8_t           s_seen;               /* ring write index at the last parse */
uint32_t          s_partialAt;          /* when the half frame was first seen; valid while s_partial */
bool              s_partial;
bool              s_open;

Link     s_link;
bool     s_wasUp;                       /* the link was up once: a loss is a fault */
uint32_t s_lastRx, s_helloAt, s_pingAt, s_upAt;
uint16_t s_pend;
uint8_t  s_state = 1u;                  /* TState value: 1 good, 2 going down, 3 fault */
uint8_t  s_led[CFG_PANEL_LEDS];         /* mode << 4 | colour */
uint8_t  s_bl;
bool     s_blSet, s_ledSet;             /* sent again to a panel that restarted, only once the PC or console set them */
uint32_t s_setEpoch;
PanelLink::Resume s_res = PanelLink::Resume::Idle;
uint8_t  s_resOp, s_resTry;
uint32_t s_resAt;
uint8_t  s_loop;                        /* 'panel loop': frames still to send as the panel (PA2 jumpered to PA3) */

struct Info {
    uint8_t ver, fwMaj, fwMin, flags, fwPat;   /* fwPat 255: a panel before 0.2.3 does not say it */
} s_info;

uint32_t s_epoch, s_epochMs;
bool     s_epochOk;

uint32_t s_nRx, s_nBad, s_nTx, s_nKey;
volatile uint8_t s_idleWr[16];          /* the DMA write index at each idle-line interrupt, for `panel raw` */
volatile uint8_t s_idleN;
uint32_t s_nBadWhy[3];                  /* bad frames by cause: length, CRC, cut off */
uint8_t  s_badRaw[3][24];               /* the ring from the SOF, at the last bad frame of each cause */
uint16_t s_badGot[3], s_badWant[3];     /* CRC cause: the CRC received and the one computed */

PA_COLD void noteBad(uint8_t why, uint8_t rd, uint16_t got, uint16_t want);   /* below, after the ring */
uint8_t  s_lastKind, s_lastId;
int8_t   s_lastVal;

/* link v2: settings and the panel's STATUS */
PA_COLD_DATA constexpr PSet kSetDef = {0u, 1u, {255u, 255u, 255u}, {0u, 0u, 0u}, 2000u, CFG_PANEL_BRIGHT_DEF, 0u, CFG_PANEL_FAN_AUTO, 0u, 0u, 0u};
PSet       s_set = kSetDef;
PSet       s_setImg;   /* what the store reads and writes: a change during a save never meets its read-back */
Store::Rec s_setRec = {{CFG_PSET_ADDR_A, CFG_PSET_ADDR_B}, CFG_PSET_MAGIC, CFG_PSET_VER, sizeof(PSet), (uint8_t *)&s_setImg, 0u, 0u,
                       Store::None};
bool              s_setAsked, s_setOk, s_saveDue;
uint8_t           s_sound[5];           /* kind, n u16, ms u16: one shot, never saved */
PanelLink::Status s_st;
bool              s_stOk;               /* a STATUS came since the link came up */

/* panel update */
Upd            s_upd;
const uint8_t *s_img;                   /* PANEL.BIN in V3F's RAM (shared SRAM), padded to 4 B */
uint32_t       s_imgLen, s_imgCrc, s_updOff, s_updAt, s_updT0, s_updLine, s_updPollAt;
uint8_t        s_updTry, s_oldMaj, s_oldMin;
bool           s_updWait, s_updAsked, s_fileHeld, s_relDue, s_badCrc;
uint8_t        s_updRes;                /* 0 none yet, 1 done, 2 failed, 3 not started (s_updWhy) */
const char    *s_updWhy = "";
uint16_t       s_updErr;                /* step << 8 | status of the last failure */

uint16_t crc16(const uint8_t *p, uint32_t n, uint16_t c = 0xFFFFu)   /* CCITT, poly 0x1021, init 0xFFFF */
{
    for (uint32_t i = 0; i < n; i++) {
        c ^= (uint16_t)((uint16_t)p[i] << 8);
        for (uint8_t b = 0; b < 8u; b++) {
            c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1);
        }
    }
    return c;
}

PA_COLD void setLink(Link l)
{
    s_link              = l;
    g_mailbox.keys.link = (uint8_t)l;
    if (l != Link::Up) {
        s_stOk                = false;
        g_mailbox.panel.flags = 0u;
    }
}

uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
void     put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

PA_COLD void publishSet()
{
    SharedPanel &m = g_mailbox.panel;
    m.theme        = s_set.theme;
    m.bright       = s_set.bright;
    m.volume       = s_set.volume;
    m.fan_mode     = s_set.fan;
}

PA_COLD void onSetSave(Store::Rec &r)
{
    if (r.res != Store::Ok) {
        Debug::print("  panel settings: save FAILED\r\n");
    }
}

PA_COLD void onSetLoad(Store::Rec &r)
{
    s_set = s_setImg;   /* the record, or the defaults copied in before the load */
    if (s_set.bl != 0u && !s_blSet) {
        s_bl    = s_set.bl > 101u ? 100u : (uint8_t)(s_set.bl - 1u);
        s_blSet = true;
        s_pend |= WBl;
    }
    if (r.res == Store::Bad || r.res == Store::Fail) {   /* blank: never saved, the defaults */
        Fault::raise(FAULT_SETTINGS, r.res == Store::Bad ? 3u : 4u, faultRuntimeSeverity(FAULT_SETTINGS));
    }
    if (s_set.theme >= CFG_PANEL_THEMES && s_set.theme != CFG_PANEL_THEME_CUSTOM) {
        s_set.theme = 0u;
    }
    if (s_set.fan > 100u) {
        s_set.fan = CFG_PANEL_FAN_AUTO;
    }
    s_setOk = true;
    publishSet();
    if (s_link == Link::Up) {   /* the panel said HELLO before the EEPROM was read */
        s_pend |= (uint16_t)(WTheme | WBright | WFan | (s_set.volSet ? WBuzzer : 0));
    }
}

/* A setting changed: to the panel now, to the EEPROM as soon as the store is free. */
PA_COLD void changed(uint16_t what)
{
    s_pend |= what;
    s_saveDue = true;
    publishSet();
}

/* V3F gets the clip player's RAM back. */
PA_COLD void updRelease()
{
    s_relDue   = !DisplayLink::request(Mbox::kReqFile, 0u, nullptr);
    s_fileHeld = s_relDue;
}

PA_COLD void updEnd(bool ok)
{
    s_upd                   = Upd::Off;
    s_updRes                = ok ? 1u : 2u;
    s_updWait               = false;
    s_img                   = nullptr;
    g_mailbox.panel.upd_pct = 0u;
    if (s_fileHeld) {
        updRelease();
    }
}

/* The update stopped after the panel was asked to leave its firmware: it waits in its loader (30 s with a valid
 * firmware, for good without one). Stays visible as its own fault until an update goes through. */
PA_COLD void updFail(const char *step, uint8_t st, uint32_t now)
{
    static PA_COLD_DATA const char *const kSt[] = {"OK", "SEQ", "LEN", "FLASH", "CRC", "BUSY", "STATE"};
    s_updErr = (uint16_t)(((uint16_t)s_upd << 8) | st);
    Debug::printf("  panel update FAILED at %s: %s\r\n", step, st == StNone ? "no answer" : st < 7u ? kSt[st] : "?");
    Fault::raise(FAULT_PANEL_UPD, s_updErr, faultRuntimeSeverity(FAULT_PANEL_UPD));
    updEnd(false);
    setLink(Link::Down);
    s_helloAt = now - CFG_PANEL_HELLO_MS;
}

PA_COLD void updInfoLine(const uint8_t *p, uint8_t n)
{
    if (n >= 28u) {
        Debug::printf("  loader busy: op %u, flash step %u, word %u, STATR %08lx, CTLR %08lx\r\n", (unsigned)p[16], (unsigned)p[17],
                      (unsigned)p[18], (unsigned long)get32(p + 20), (unsigned long)get32(p + 24));
    }
}

/* A frame while the update owns the link. true = it was the update's. */
PA_COLD bool updFrame(uint8_t type, const uint8_t *p, uint8_t n, uint32_t now)
{
    if (type != PUpdate && (type < LReady || type > (LInfo | LAns))) {
        return false;
    }
    const uint8_t st = n >= 1u ? p[0] : (uint8_t)StNone;
    switch (s_upd) {
    case Upd::Update:
        if (type == PUpdate) {
            s_upd     = Upd::Ready;
            s_updWait = false;
            s_updAt   = now;
        }
        break;
    case Upd::Ready:
        if (type == LReady) {
            s_upd     = Upd::Info;
            s_updTry  = 0u;
            s_updWait = false;
        }
        break;
    case Upd::Info:
        if (type == (LInfo | LAns) && n >= 3u) {
            Debug::printf("  panel loader %u: firmware %s\r\n", (unsigned)p[1], (p[2] & 1u) ? "valid" : "none");
            s_upd     = Upd::Start;
            s_updTry  = 0u;
            s_updWait = false;
        }
        break;
    case Upd::Start:
        if (type == (LStart | LAns)) {
            if (st != StOk) {
                updFail("START", st, now);
                break;
            }
            s_upd     = Upd::Data;
            s_updOff  = 0u;
            s_updLine = 0u;
            s_updTry  = 0u;
            s_updWait = false;
        }
        break;
    case Upd::Data:
        if (type == (LData | LAns) && n >= 5u) {
            const uint32_t next = get32(p + 1);
            if (st == StBusy) {
                s_upd     = Upd::Busy;
                s_updTry  = 0u;
                s_updWait = false;
                break;
            }
            if ((st != StOk && st != StSeq) || next > s_imgLen || (next & 3u) != 0u) {
                updFail("DATA", st, now);
                break;
            }
            if (st == StSeq) {
                Debug::printf("  loader expects %lu, sending from there\r\n", (unsigned long)next);
            }
            s_updOff  = next;
            s_updTry  = 0u;
            s_updWait = false;
            if (next - s_updLine >= CFG_PANEL_UPD_LINE_BYTES || next == s_imgLen) {
                s_updLine               = next;
                g_mailbox.panel.upd_pct = (uint8_t)(next * 100u / s_imgLen);
                Debug::printf("  %6lu / %lu B  %lu ms\r\n", (unsigned long)next, (unsigned long)s_imgLen, (unsigned long)(now - s_updT0));
            }
            if (next == s_imgLen) {
                s_upd = Upd::End;
            }
        }
        break;
    case Upd::Busy:
        if (type == (LInfo | LAns)) {
            updInfoLine(p, n);
            s_upd = Upd::Data;   /* the step that failed, for the fault */
            updFail("DATA", StBusy, now);
        }
        break;
    case Upd::End:
        if (type == (LEnd | LAns)) {
            if (st != StOk) {
                if (n >= 9u) {
                    Debug::printf("  loader CRC32 %08lx, sent %08lx\r\n", (unsigned long)get32(p + 5),
                                  (unsigned long)(s_badCrc ? ~s_imgCrc : s_imgCrc));
                }
                updFail("END", st, now);
                break;
            }
            Debug::printf("  END OK: CRC32 matches, record written, %lu ms for %lu B\r\n", (unsigned long)(now - s_updT0),
                          (unsigned long)s_imgLen);
            s_upd     = Upd::Boot;
            s_updTry  = 0u;
            s_updWait = false;
        }
        break;
    case Upd::Boot:
        if (type == (LBoot | LAns)) {
            if (st != StOk) {
                updFail("BOOT", st, now);
                break;
            }
            Debug::print("  BOOT: panel firmware starting\r\n");
            s_upd     = Upd::Hello;   /* schedule() sends HELLO again */
            s_updAt   = now;
            s_updWait = false;
            setLink(Link::Down);
            s_helloAt = now - CFG_PANEL_HELLO_MS;
        }
        break;
    default:
        break;
    }
    return true;
}

PA_COLD void push(uint8_t kind, uint8_t id, int8_t val)
{
    SharedKeys &k = g_mailbox.keys;
    k.ev[k.wr & 7u] = Mbox::keyPack(kind, id, val);
    mboxFence();
    k.wr = (uint8_t)(k.wr + 1u);   /* V3F reads the event only after the count moved */
    PanelUi::key(kind, id);        /* OUTPUT acts here, on the main core */
    s_nKey++;
    s_lastKind = kind;
    s_lastId   = id;
    s_lastVal  = val;
}

PA_COLD void gotFrame(uint8_t type, const uint8_t *p, uint8_t n, uint32_t now)
{
    if (s_upd >= Upd::Update && updFrame(type, p, n, now)) {
        return;
    }
    if (type != PHello && s_link != Link::Up) {
        return;   /* events only from a panel that said HELLO */
    }
    switch (type) {
    case PHello:
        if (n >= 4u) {
            s_info = {p[0], p[1], p[2], p[3], n > 4u ? p[4] : (uint8_t)255u};
            s_upAt = now;
            if (s_upd >= Upd::Update) {
                break;   /* a firmware HELLO in the middle of an update: the update's own answers decide */
            }
            /* a panel that restarted gets our state again, and its settings from the EEPROM */
            s_pend |= (uint16_t)(WState | WRtcGet | (s_ledSet ? WLed : 0) | (s_blSet ? WBl : 0));
            if (s_setOk) {
                s_pend |= (uint16_t)(WTheme | WBright | WFan | (s_set.volSet ? WBuzzer : 0));
            }
            if (s_link != Link::Up) {
                Debug::printf("  panel up: link v%u, fw %u.%u\r\n", (unsigned)p[0], (unsigned)p[1], (unsigned)p[2]);
            }
            setLink(Link::Up);
            s_wasUp = true;
            Fault::clear(FAULT_PANEL);
            if (s_upd == Upd::Hello) {
                Debug::printf("  panel update done: fw %u.%u, was %u.%u, %lu ms in all\r\n", (unsigned)p[1], (unsigned)p[2],
                              (unsigned)s_oldMaj, (unsigned)s_oldMin, (unsigned long)(now - s_updT0));
                Fault::clear(FAULT_PANEL_UPD);
                updEnd(true);
            }
        }
        break;
    case PKey:
        if (n >= 2u && p[1] >= Mbox::kKeyDown && p[1] <= Mbox::kKeyRepeat) {
            push(p[1], p[0], 0);
        }
        break;
    case PEnc:
        if (n >= 1u) {
            push(Mbox::kEnc, 0u, (int8_t)p[0]);
        }
        break;
    case PPower:
        if (n >= 1u) {
            push(Mbox::kPower, 0u, (int8_t)p[0]);
            if (p[0] == 4u) {
                ScpiBoard::powerDown();
            }
        }
        break;
    case PRtc:
        if (n >= 5u && p[0] != 0u) {
            s_epoch   = (uint32_t)p[1] | ((uint32_t)p[2] << 8) | ((uint32_t)p[3] << 16) | ((uint32_t)p[4] << 24);
            s_epochMs = now;
            s_epochOk = true;
        }
        break;
    case PStatus:   /* in_mV u16, out_mV u16, fan_rpm u16, fan_pct u8, ntc_dC i16, flags u8 */
        if (n >= 10u) {
            s_st.inMv   = (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
            s_st.outMv  = (uint16_t)(p[2] | ((uint16_t)p[3] << 8));
            s_st.fanRpm = (uint16_t)(p[4] | ((uint16_t)p[5] << 8));
            s_st.fanPct = p[6];
            s_st.ntcDc  = (int16_t)(uint16_t)(p[7] | ((uint16_t)p[8] << 8));
            s_st.flags  = (uint8_t)(p[9] & (Mbox::kPanelInGood | Mbox::kPanelFanStall | Mbox::kPanelNtcOpen));
            s_stOk      = true;
            SharedPanel &m = g_mailbox.panel;
            m.in_mv        = s_st.inMv;
            m.out_mv       = s_st.outMv;
            m.fan_rpm      = s_st.fanRpm;
            m.ntc_dc       = s_st.ntcDc;
            m.fan_pct      = s_st.fanPct;
            m.flags        = (uint8_t)(s_st.flags | Mbox::kPanelFresh);
        }
        break;
    case PResume:
        if (n >= 1u && s_resOp != 0u && s_res == PanelLink::Resume::Asked) {
            s_res = p[0] == 1u ? PanelLink::Resume::Armed : p[0] == 2u ? PanelLink::Resume::TooSoon : PanelLink::Resume::Refused;
        }
        break;
    default:
        break;   /* PONG and unknown types: the frame itself proves the link */
    }
}

/* One pass over the ring: every complete frame is handled. Resync by dropping one byte at a time. */
PA_COLD void noteBad(uint8_t why, uint8_t rd, uint16_t got, uint16_t want)   /* a record for `panel raw`, not a mask */
{
    s_nBadWhy[why]++;
    for (uint8_t i = 0u; i < sizeof s_badRaw[0]; i++) {
        s_badRaw[why][i] = s_rx[(uint8_t)(rd + i)];
    }
    s_badGot[why]  = got;
    s_badWant[why] = want;
}

void parse(uint32_t now)
{
    const uint8_t wr = (uint8_t)(CFG_PANEL_RX_RING - Dma2::ch(kRxCh)->CNTR);
    for (;;) {
        const uint8_t have = (uint8_t)(wr - s_rd);
        if (have == 0u) {
            s_partial = false;
            return;
        }
        if (s_rx[s_rd] != kSof) {
            s_rd++;
            continue;
        }
        if (have < 2u) {
            break;
        }
        const uint8_t len = s_rx[(uint8_t)(s_rd + 1u)];   /* type + payload */
        if (len < 1u || len > CFG_PANEL_PAYLOAD_MAX) {
            noteBad(0u, s_rd, 0u, 0u);
            s_nBad++;
            s_rd++;
            continue;
        }
        if (have < (uint8_t)(len + 4u)) {
            break;   /* not all here yet */
        }
        uint8_t f[CFG_PANEL_PAYLOAD_MAX + 1u];   /* len, type, payload */
        for (uint8_t i = 0; i <= len; i++) {
            f[i] = s_rx[(uint8_t)(s_rd + 1u + i)];
        }
        const uint16_t got = (uint16_t)(s_rx[(uint8_t)(s_rd + 2u + len)] | ((uint16_t)s_rx[(uint8_t)(s_rd + 3u + len)] << 8));
        if (crc16(f, (uint32_t)len + 1u) != got) {
            noteBad(1u, s_rd, got, crc16(f, (uint32_t)len + 1u));
            s_nBad++;
            s_rd++;
            continue;
        }
        s_rd = (uint8_t)(s_rd + len + 4u);
        s_partial = false;   /* the next half frame gets its own stamp */
        s_nRx++;
        s_lastRx = now;
        gotFrame(f[1], &f[2], (uint8_t)(len - 1u), now);
    }
    /* a frame is half there */
    /* 12-21: was `now | 1` as the stamp with 0 meaning none: an even `now` stored a stamp 1 ms ahead, the next pass in
     * the same ms read an age of 2^32 - 1 and dropped every frame still landing (every STATUS, 15 bytes) as cut off. */
    if (!s_partial) {
        s_partial   = true;
        s_partialAt = millis();
    } else if (msSince(s_partialAt) > CFG_PANEL_PARTIAL_MS) {
        s_partial = false;
        noteBad(2u, s_rd, 0u, 0u);
        s_nBad++;
        s_rd++;
    }
}

PA_COLD void updStep(uint32_t now);   /* below: it needs send() */

bool txIdle()
{
    if (s_txBusy && (DMA2->INTFR & Dma2::tcif(kTxCh)) != 0u) {
        DMA2->INTFCR = Dma2::all(kTxCh);
        s_txBusy     = false;
    }
    return !s_txBusy;
}

void send(uint8_t type, const uint8_t *p, uint8_t n)
{
    s_tx[0] = kSof;
    s_tx[1] = (uint8_t)(n + 1u);
    s_tx[2] = type;
    for (uint8_t i = 0; i < n; i++) {
        s_tx[3u + i] = p[i];
    }
    const uint16_t c = crc16(&s_tx[1], (uint32_t)n + 2u);
    s_tx[3u + n]     = (uint8_t)c;
    s_tx[4u + n]     = (uint8_t)(c >> 8);
    s_txBusy         = true;
    s_nTx++;
    Dma2::go(kTxCh, s_tx, (uint16_t)(n + 5u));
}

/* bench loopback: this side plays the panel */
PA_COLD void loopback()
{
    static const uint8_t kHello[4] = {CFG_PANEL_VER, 1u, 0u, 1u}, kKey[2] = {3u, Mbox::kKeyDown}, kEnc[1] = {2u};
    const uint8_t        step      = s_loop--;
    if (step == 3u) {
        send(PHello, kHello, 4u);
    } else if (step == 2u) {
        send(PKey, kKey, 2u);
    } else {
        send(PEnc, kEnc, 1u);
    }
}

PA_COLD void hello(uint32_t now)
{
    s_helloAt       = now;
    const uint8_t h[2] = {CFG_PANEL_VER, 0u};
    send(THello, h, 2u);
    if (s_link == Link::Down) {
        setLink(Link::Hello);
    }
}

/* What the panel is to be told, one frame a call. false = nothing. */
PA_COLD bool sendPend()
{
    if (s_pend & WResume) {   /* first: VBUS may go in 25 ms */
        s_pend &= (uint16_t)~WResume;
        send(TResume, &s_resOp, 1u);
        s_resAt = millis();
    } else if (s_pend & WLed) {
        s_pend &= (uint16_t)~WLed;
        uint8_t b[CFG_PANEL_LEDS + 2u] = {0u, CFG_PANEL_LEDS};
        memcpy(&b[2], s_led, CFG_PANEL_LEDS);
        send(TLed, b, (uint8_t)(CFG_PANEL_LEDS + 2u));
    } else if (s_pend & WBl) {
        s_pend &= (uint16_t)~WBl;
        send(TBl, &s_bl, 1u);
    } else if (s_pend & WRtcSet) {
        s_pend &= (uint16_t)~WRtcSet;
        const uint8_t b[4] = {(uint8_t)s_setEpoch, (uint8_t)(s_setEpoch >> 8), (uint8_t)(s_setEpoch >> 16),
                              (uint8_t)(s_setEpoch >> 24)};
        send(TRtcSet, b, 4u);
        s_pend |= WRtcGet;   /* read it back */
    } else if (s_pend & WRtcGet) {
        s_pend &= (uint16_t)~WRtcGet;
        send(TRtcGet, nullptr, 0u);
    } else if (s_pend & WState) {
        s_pend &= (uint16_t)~WState;
        send(TState, &s_state, 1u);
        s_state = 1u;   /* 2 is said once */
    } else if (s_pend & WTheme) {
        s_pend &= (uint16_t)~WTheme;
        if (s_set.theme == CFG_PANEL_THEME_CUSTOM) {
            const uint8_t b[10] = {CFG_PANEL_THEME_CUSTOM, s_set.fx, s_set.a[0], s_set.a[1], s_set.a[2], s_set.b[0], s_set.b[1],
                                   s_set.b[2], (uint8_t)s_set.periodMs, (uint8_t)(s_set.periodMs >> 8)};
            send(TTheme, b, 10u);
        } else {
            send(TTheme, &s_set.theme, 1u);
        }
    } else if (s_pend & WBright) {
        s_pend &= (uint16_t)~WBright;
        send(TLedBright, &s_set.bright, 1u);
    } else if (s_pend & WBuzzer) {
        s_pend &= (uint16_t)~WBuzzer;
        send(TBuzzer, &s_set.volume, 1u);
    } else if (s_pend & WFan) {
        s_pend &= (uint16_t)~WFan;
        send(TFan, &s_set.fan, 1u);
    } else if (s_pend & WSound) {
        s_pend &= (uint16_t)~WSound;
        send(TSound, s_sound, 5u);
    } else {
        return false;
    }
    return true;
}

/* No answer: asked again, then it counts as no */
PA_COLD void resumeAgain()
{
    if (++s_resTry < CFG_PANEL_RESUME_TRIES) {
        s_pend |= WResume;
    } else {
        s_res = PanelLink::Resume::NoAnswer;
    }
}

void schedule(uint32_t now)
{
    if (!txIdle()) {
        return;
    }
    if (s_loop != 0u) {
        loopback();
        return;
    }
    if (s_upd >= Upd::Update) {   /* the update owns the link: no HELLO, no PING */
        updStep(now);
        return;
    }
    if (s_link != Link::Up) {
        if (now - s_helloAt >= CFG_PANEL_HELLO_MS) {
            hello(now);
        }
        return;
    }
    if (s_res == PanelLink::Resume::Asked && (s_pend & WResume) == 0u && now - s_resAt >= CFG_PANEL_RESUME_MS) {
        resumeAgain();
    }
    if (s_pend != 0u && sendPend()) {
        return;
    }
    if (now - s_pingAt >= CFG_PANEL_PING_MS) {
        s_pingAt = now;
        send(TPing, nullptr, 0u);
    }
}

/* The update's own frames, one at a time: send, wait for the answer (updFrame), again after the time limit. */
PA_COLD void updStep(uint32_t now)
{
    if (s_upd == Upd::Ready) {   /* the panel resets into its loader; its READY is muted until it hears us: ask anyway */
        if (now - s_updAt >= CFG_PANEL_UPD_READY_MS) {
            s_upd     = Upd::Info;
            s_updTry  = 0u;
            s_updWait = false;
        }
        return;
    }
    if (s_updWait) {
        if (now - s_updAt < (s_upd == Upd::End ? CFG_PANEL_UPD_END_MS : CFG_PANEL_UPD_ANS_MS)) {
            return;
        }
        s_updWait = false;
        if (++s_updTry >= (s_upd == Upd::End ? 1u : CFG_PANEL_UPD_TRIES)) {
            switch (s_upd) {
            case Upd::Update:   /* no firmware answered: the panel may sit in its loader already */
                s_upd    = Upd::Info;
                s_updTry = 0u;
                break;
            case Upd::Info:  updFail("INFO", StNone, now); return;
            case Upd::Start: updFail("START", StNone, now); return;
            case Upd::Busy:
                s_upd = Upd::Data;
                updFail("DATA", StBusy, now);
                return;
            case Upd::Data: updFail("DATA", StNone, now); return;
            case Upd::End:  updFail("END", StNone, now); return;
            default:        updFail("BOOT", StNone, now); return;
            }
        }
    }
    uint8_t b[CFG_PANEL_UPD_DATA + 4u];
    switch (s_upd) {
    case Upd::Update: send(TUpdate, nullptr, 0u); break;
    case Upd::Info:
    case Upd::Busy:   send(LInfo, nullptr, 0u); break;
    case Upd::Start:
        put32(b, s_imgLen);
        put32(b + 4, s_badCrc ? ~s_imgCrc : s_imgCrc);
        send(LStart, b, 8u);
        break;
    case Upd::Data: {
        const uint32_t left = s_imgLen - s_updOff;
        const uint8_t  k    = (uint8_t)(left < CFG_PANEL_UPD_DATA ? left : CFG_PANEL_UPD_DATA);
        put32(b, s_updOff);
        memcpy(b + 4, s_img + s_updOff, k);
        send(LData, b, (uint8_t)(k + 4u));
        break;
    }
    case Upd::End:  send(LEnd, nullptr, 0u); break;
    case Upd::Boot: send(LBoot, nullptr, 0u); break;
    default:        return;
    }
    s_updWait = true;
    s_updAt   = now;
}

/* Before the panel is touched: the file from the card (V3F reads it), then its CRC32, a piece per pass. */
PA_COLD void updPrep(uint32_t now)
{
    if (s_upd == Upd::Crc) {
        const uint32_t left = (s_imgLen - s_updOff) / 4u;
        const uint32_t k    = left < CFG_PANEL_UPD_CRC_WORDS ? left : CFG_PANEL_UPD_CRC_WORDS;
        s_imgCrc            = PanelCrc::words(s_imgCrc, s_img + s_updOff, k);
        s_updOff += k * 4u;
        if (s_updOff < s_imgLen) {
            return;
        }
        Debug::printf("  image %lu B, CRC32 %08lx\r\n", (unsigned long)s_imgLen, (unsigned long)s_imgCrc);
        s_oldMaj  = s_info.fwMaj;
        s_oldMin  = s_info.fwMin;
        s_updOff  = 0u;
        s_updT0   = now;
        s_updTry  = 0u;
        s_updWait = false;
        s_upd     = s_link == Link::Up ? Upd::Update : Upd::Info;   /* no firmware talking: ask for the loader at once */
        setLink(Link::Updating);
        return;
    }
    if (now - s_updPollAt < CFG_PANEL_UPD_POLL_MS) {   /* the mailbox is shared SRAM: never polled every pass */
        return;
    }
    s_updPollAt = now;
    if (!s_updAsked) {
        s_updAsked = DisplayLink::request(Mbox::kReqFile, 1u, CFG_PANEL_FILE_NAME);
        s_fileHeld = s_updAsked;
    } else if (DisplayLink::idle()) {   /* V3F took the request: file_state is this file's */
        static PA_COLD_DATA const char *const kWhy[] = {"display busy, try again", "",          "",
                                           "no SD card",              "no PANEL.BIN on the card",
                                           "PANEL.BIN too big",       "SD read error"};
        const SharedDisp &d  = g_mailbox.disp;
        const uint8_t     st = d.file_state;
        if (st == Mbox::kFileReady && d.file_bytes != 0u && d.file_bytes <= CFG_PANEL_IMG_MAX && (d.file_bytes & 3u) == 0u) {
            s_img    = reinterpret_cast<const uint8_t *>((uintptr_t)d.file_addr);
            s_imgLen = d.file_bytes;
            s_imgCrc = PanelCrc::kInit;
            s_updOff = 0u;
            s_upd    = Upd::Crc;
            return;
        }
        if (st != Mbox::kFileLoading) {   /* the panel was not touched: no fault */
            s_updWhy = st <= Mbox::kFileReadError && kWhy[st][0] != '\0' ? kWhy[st] : "bad file";
            Debug::printf("  panel update: %s\r\n", s_updWhy);
            updEnd(false);
            s_updRes = 3u;
            return;
        }
    }
    if (now - s_updAt > CFG_PANEL_UPD_FILE_MS) {
        s_updWhy = "no file from the display";
        Debug::printf("  panel update: %s\r\n", s_updWhy);
        updEnd(false);
        s_updRes = 3u;
    }
}

/* Unix seconds to date and time (days from civil, H. Hinnant). */
PA_COLD void civil(uint32_t t, char *out, size_t n)
{
    const uint32_t days = t / 86400u, sec = t % 86400u;
    const int32_t  z    = (int32_t)days + 719468;
    const int32_t  era  = z / 146097;
    const uint32_t doe  = (uint32_t)(z - era * 146097);
    const uint32_t yoe  = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const uint32_t doy  = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const uint32_t mp   = (5u * doy + 2u) / 153u;
    const uint32_t d    = doy - (153u * mp + 2u) / 5u + 1u;
    const uint32_t m    = mp < 10u ? mp + 3u : mp - 9u;
    const uint32_t y    = yoe + (uint32_t)era * 400u + (m <= 2u ? 1u : 0u);
    Fmt::format(out, n, "%04u-%02u-%02u %02u:%02u:%02u", (unsigned)y, (unsigned)m, (unsigned)d, (unsigned)(sec / 3600u),
                (unsigned)(sec / 60u % 60u), (unsigned)(sec % 60u));
}

PA_COLD bool num(const char *s, unsigned long max, unsigned long &v)
{
    char *end = nullptr;
    v         = strtoul(s, &end, 0);
    return end != s && *end == '\0' && v <= max;
}

PA_COLD bool hex6(const char *s, unsigned long &v)
{
    char *end = nullptr;
    v         = strtoul(s, &end, 16);
    return end == s + 6 && *end == '\0';
}

PA_COLD void cmdPanel(uint8_t argc, char **argv)
{
    unsigned long a = 0u, b = 0u, c = 0u;
    if (argc >= 2u && strcmp(argv[1], "led") == 0) {   /* led <0-24> <mode 0-4> <colour 0-15> */
        if (argc == 5u && num(argv[2], CFG_PANEL_LEDS - 1u, a) && num(argv[3], 4u, b) && num(argv[4], 15u, c)) {
            PanelLink::setLed((uint8_t)a, (uint8_t)b, (uint8_t)c);
            return;
        }
        Debug::printf("  panel led <0-24> <mode 0-4> <colour 0-15>\r\n");
        return;
    }
    if (argc == 2u && strcmp(argv[1], "loop") == 0) {   /* PA2 jumpered to PA3: HELLO, key 3 down, encoder +2 */
        s_loop = 3u;
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "bl") == 0) {
        if (argc == 3u && num(argv[2], 100u, a)) {
            PanelLink::setBacklight((uint8_t)a);
            return;
        }
        Debug::printf("  panel bl <0-100>\r\n");
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "rtc") == 0) {
        if (argc == 4u && strcmp(argv[2], "set") == 0 && num(argv[3], 0xFFFFFFFFul, a)) {
            PanelLink::setEpoch((uint32_t)a);
            return;
        }
        uint32_t e;
        if (!PanelLink::epochNow(e)) {
            Debug::printf("  rtc: never synced\r\n");
            return;
        }
        char t[24];
        civil(e, t, sizeof(t));
        Debug::printf("  rtc %lu  %s UTC\r\n", (unsigned long)e, t);
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "theme") == 0) {
        unsigned long fx = 0u, ca = 0u, cb = 0u, ms = 0u;
        if (argc == 3u && num(argv[2], CFG_PANEL_THEMES - 1u, a)) {
            PanelLink::setTheme((uint8_t)a);
            return;
        }
        if (argc == 7u && strcmp(argv[2], "custom") == 0 && num(argv[3], CFG_PANEL_FX - 1u, fx) && hex6(argv[4], ca) &&
            hex6(argv[5], cb) && num(argv[6], CFG_PANEL_PERIOD_MAX_MS, ms) && ms >= CFG_PANEL_PERIOD_MIN_MS) {
            PanelLink::setThemeCustom((uint8_t)fx, (uint32_t)ca, (uint32_t)cb, (uint16_t)ms);
            return;
        }
        Debug::printf("  panel theme <0-%u>\r\n  panel theme custom <fx 0-%u> <rrggbb> <rrggbb> <ms %u-%u>\r\n",
                      (unsigned)(CFG_PANEL_THEMES - 1u), (unsigned)(CFG_PANEL_FX - 1u), (unsigned)CFG_PANEL_PERIOD_MIN_MS,
                      (unsigned)CFG_PANEL_PERIOD_MAX_MS);
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "bright") == 0) {
        if (argc == 3u && num(argv[2], 255u, a)) {
            PanelLink::setLedBright((uint8_t)a);
            return;
        }
        Debug::printf("  panel bright <0-255>\r\n");
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "vol") == 0) {
        if (argc == 3u && num(argv[2], 255u, a)) {
            PanelLink::setVolume((uint8_t)a);
            return;
        }
        Debug::printf("  panel vol <0-255>\r\n");
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "fan") == 0) {
        if (argc == 3u && strcmp(argv[2], "auto") == 0) {
            PanelLink::setFan(CFG_PANEL_FAN_AUTO);
            return;
        }
        if (argc == 3u && num(argv[2], 100u, a)) {
            PanelLink::setFan((uint8_t)a);
            return;
        }
        Debug::printf("  panel fan <0-100|auto>\r\n");
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "sound") == 0) {
        if (argc == 5u && strcmp(argv[2], "tone") == 0 && num(argv[3], 65535u, a) && num(argv[4], 65535u, b)) {
            PanelLink::sound(0u, (uint16_t)a, (uint16_t)b);
            return;
        }
        if (argc == 4u && strcmp(argv[2], "jingle") == 0 && num(argv[3], 65535u, a)) {
            PanelLink::sound(1u, (uint16_t)a, 0u);
            return;
        }
        Debug::printf("  panel sound tone <Hz> <ms>\r\n  panel sound jingle <n>\r\n");
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "update") == 0) {   /* 'update badcrc': test, the loader must refuse it at END */
        const bool bad = argc == 3u && strcmp(argv[2], "badcrc") == 0;
        if (argc == 2u || bad) {
            Debug::printf("  %s\r\n", PanelLink::update(bad) ? "panel update: reading PANEL.BIN" : "update running");
            return;
        }
        Debug::printf("  panel update\r\n");
        return;
    }
    if (argc == 2u && strcmp(argv[1], "raw") == 0) {   /* the last bad frame of each cause, raw from the SOF */
        static PA_COLD_DATA const char *const kWhy[] = {"length", "crc", "cut off"};
        for (uint8_t w = 0u; w < 3u; w++) {
            Debug::printf("  %s %lu  got %04x want %04x :", kWhy[w], (unsigned long)s_nBadWhy[w], (unsigned)s_badGot[w],
                          (unsigned)s_badWant[w]);
            for (uint8_t i = 0u; i < sizeof s_badRaw[0]; i++) {
                Debug::printf(" %02x", (unsigned)s_badRaw[w][i]);
            }
            Debug::print("\r\n");
        }
        const uint8_t n0 = s_idleN, wr = (uint8_t)(CFG_PANEL_RX_RING - Dma2::ch(kRxCh)->CNTR);
        Debug::printf("  wr %u, idle at:", (unsigned)wr);
        for (uint8_t i = 16u; i > 0u; i--) {
            Debug::printf(" %u", (unsigned)s_idleWr[(uint8_t)(n0 - i) & 15u]);
        }
        Debug::print("\r\n  last 64:");
        for (uint8_t i = 64u; i > 0u; i--) {
            Debug::printf(" %02x", (unsigned)s_rx[(uint8_t)(wr - i)]);
        }
        Debug::print("\r\n");
        return;
    }
    if (argc >= 2u) {
        Debug::printf("  panel [led|bl|rtc|theme|bright|vol|fan|sound|update|loop|raw]\r\n");
        return;
    }
    static PA_COLD_DATA const char *const kLink[] = {"down", "hello sent", "up", "updating"};
    Debug::printf("  link %s  panel v%u fw %u.%u flags %02x  up %lu ms ago\r\n", kLink[(uint8_t)s_link],
                  (unsigned)s_info.ver, (unsigned)s_info.fwMaj, (unsigned)s_info.fwMin, (unsigned)s_info.flags,
                  (unsigned long)(s_link == Link::Up ? millis() - s_upAt : 0u));
    Debug::printf("  rx %lu bad %lu uart %lu  tx %lu  keys %lu  last %u/%u/%d\r\n", (unsigned long)s_nRx,
                  (unsigned long)s_nBad, (unsigned long)s_uartErr, (unsigned long)s_nTx, (unsigned long)s_nKey,
                  (unsigned)s_lastKind, (unsigned)s_lastId, (int)s_lastVal);
    if (s_set.theme == CFG_PANEL_THEME_CUSTOM) {
        Debug::printf("  theme custom fx %u %02x%02x%02x %02x%02x%02x %u ms", (unsigned)s_set.fx, (unsigned)s_set.a[0],
                      (unsigned)s_set.a[1], (unsigned)s_set.a[2], (unsigned)s_set.b[0], (unsigned)s_set.b[1], (unsigned)s_set.b[2],
                      (unsigned)s_set.periodMs);
    } else {
        Debug::printf("  theme %u", (unsigned)s_set.theme);
    }
    Debug::printf("  bright %u  vol ", (unsigned)s_set.bright);
    if (s_set.volSet) {
        Debug::printf("%u", (unsigned)s_set.volume);
    } else {
        Debug::print("panel's own");
    }
    if (s_set.fan == CFG_PANEL_FAN_AUTO) {
        Debug::print("  fan auto");
    } else {
        Debug::printf("  fan %u %%", (unsigned)s_set.fan);
    }
    Debug::printf("  saved #%lu%s\r\n", (unsigned long)s_setRec.seq, s_setOk ? "" : ", not read yet");
    if (!s_stOk) {
        Debug::print("  status: none\r\n");
    } else {
        Debug::printf("  status: in %u mV%s, out %u mV, fan %u rpm %u %%%s, ntc ", (unsigned)s_st.inMv,
                      (s_st.flags & Mbox::kPanelInGood) ? "" : " NOT GOOD", (unsigned)s_st.outMv, (unsigned)s_st.fanRpm,
                      (unsigned)s_st.fanPct, (s_st.flags & Mbox::kPanelFanStall) ? " STALLED" : "");
        if (s_st.ntcDc == CFG_PANEL_NTC_NONE || (s_st.flags & Mbox::kPanelNtcOpen)) {
            Debug::print("none\r\n");
        } else {
            Debug::printf("%s%d.%u C\r\n", s_st.ntcDc < 0 ? "-" : "", abs(s_st.ntcDc) / 10, (unsigned)(abs(s_st.ntcDc) % 10));
        }
    }
    if (s_upd != Upd::Off) {
        Debug::printf("  update: step %u, %lu / %lu B\r\n", (unsigned)s_upd, (unsigned long)s_updOff, (unsigned long)s_imgLen);
    } else if (s_updRes == 2u) {
        Debug::printf("  update: FAILED, step %u status %u\r\n", (unsigned)(s_updErr >> 8), (unsigned)(s_updErr & 255u));
    } else if (s_updRes == 3u) {
        Debug::printf("  update: not started, %s\r\n", s_updWhy);
    } else if (s_updRes == 1u) {
        Debug::print("  update: done\r\n");
    }
}

}  // namespace

/* The idle-line interrupt: reading STATR then DATAR clears IDLE and the error flags. The line was idle, so the DMA
 * has taken the last byte already and the dummy DATAR read takes nothing. */
extern "C" void USART2_IRQHandler(void) PA_IRQ;
extern "C" void USART2_IRQHandler(void)
{
    const uint16_t st = USART2->STATR;
    (void)USART2->DATAR;
    s_idleWr[s_idleN & 15u] = (uint8_t)(CFG_PANEL_RX_RING - Dma2::ch(kRxCh)->CNTR);
    s_idleN                 = (uint8_t)(s_idleN + 1u);
    if (st & (USART_STATR_PE | USART_STATR_FE | USART_STATR_NE | USART_STATR_ORE)) {
        s_uartErr = s_uartErr + 1u;
    }
}

namespace PanelLink {

PA_COLD Ladder::Status begin()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART2, ENABLE);
    pinAlternate(PIN_TX_TO_DISPLAY, CFG_PANEL_AF, GPIO_Mode_AF_PP, GPIO_Speed_High);
    pinAlternate(PIN_RX_FROM_DISPLAY, CFG_PANEL_AF, GPIO_Mode_IN_FLOATING, GPIO_Speed_High);

    /* 8N1, TX + RX, registers as DbgUart (no SDK divider code): BRR = HCLK / baud, rounded. */
    USART2->CTLR2 = (uint16_t)(USART2->CTLR2 & ~USART_CTLR2_STOP);
    USART2->CTLR1 = (uint16_t)((USART2->CTLR1 & ~(USART_CTLR1_M | USART_CTLR1_PCE | USART_CTLR1_PS | USART_CTLR1_TE |
                                                  USART_CTLR1_RE)) | USART_CTLR1_TE | USART_CTLR1_RE);
    USART2->CTLR3 = (uint16_t)(USART2->CTLR3 & ~(USART_CTLR3_RTSE | USART_CTLR3_CTSE));
    USART2->BRR   = (uint16_t)((CFG_HCLK_HZ + CFG_PANEL_BAUD / 2u) / CFG_PANEL_BAUD);

    Dma2::setup(kTxCh, CFG_DMAREQ_USART2_TX, &USART2->DATAR, true, false, 1u, DMA_Priority_Low);
    Dma2::setup(kRxCh, CFG_DMAREQ_USART2_RX, &USART2->DATAR, false, true, 1u, DMA_Priority_Medium);
    s_rd = 0u;
    Dma2::go(kRxCh, s_rx, CFG_PANEL_RX_RING);

    USART2->CTLR3 |= USART_CTLR3_DMAT | USART_CTLR3_DMAR;
    USART2->CTLR1 |= USART_CTLR1_IDLEIE;
    USART2->CTLR1 |= USART_CTLR1_UE;
    NVIC_EnableIRQ(USART2_IRQn);

    s_open = true;
    setLink(Link::Down);
    s_lastRx = s_helloAt = millis();
    s_helloAt -= CFG_PANEL_HELLO_MS;   /* first HELLO on the first pass */
    return Ladder::OK;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    const bool on  = (USART2->CTLR1 & (USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE)) ==
                     (USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE);
    const bool dma = (Dma2::ch(kRxCh)->CFGR & DMA_CFGR1_EN) != 0u;
    if (!on || !dma) {
        Fmt::format(detail, n, "USART2 %s, RX DMA %s", on ? "on" : "OFF", dma ? "on" : "OFF");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "%lu baud, %s", (unsigned long)CFG_PANEL_BAUD,
                s_link == Link::Up ? "panel up" : "no panel yet");
    return Ladder::OK;
}

PA_COLD static void lost(uint32_t now)
{
    setLink(Link::Down);
    Debug::printf("  panel link lost\r\n");
    if (s_wasUp) {
        Fault::raise(FAULT_PANEL, (uint16_t)((now - s_lastRx) / 1000u), faultRuntimeSeverity(FAULT_PANEL));
    }
}

void task()   /* hot: every main-loop pass, with schedule() and txIdle() */
{
    if (!s_open) {
        return;
    }
    const uint32_t now = millis();
    const uint8_t  wr  = (uint8_t)(CFG_PANEL_RX_RING - Dma2::ch(kRxCh)->CNTR);
    if (wr != s_seen || (s_partial && msSince(s_partialAt) > CFG_PANEL_PARTIAL_MS)) {
        s_seen = wr;
        parse(now);   /* bytes are used as they land; a frame that stopped half way is dropped */
    }
    if (s_upd == Upd::File || s_upd == Upd::Crc) {
        updPrep(now);
    } else if (s_upd == Upd::Hello && now - s_updAt > CFG_PANEL_UPD_HELLO_MS) {
        s_upd = Upd::Boot;   /* the step it never came back from */
        updFail("HELLO", StNone, now);
    }
    if (!s_setAsked) {   /* after the boot loads of Cal and Settings: the store takes one record at a time */
        if (Settings::done() && !Store::busy()) {
            s_setImg   = s_set;
            s_setAsked = Store::load(s_setRec, onSetLoad);
        }
    } else if (s_saveDue && s_setOk && !Store::busy()) {
        s_setImg  = s_set;
        s_saveDue = !Store::save(s_setRec, onSetSave);
    }
    if (s_relDue) {
        updRelease();
    }
    static bool lit;
    if (Relay::k1Closed() != lit) {   /* owner 12-28: OUTPUT stays lit while the output is on */
        lit = !lit;
        setLed(CFG_PANEL_LED_OUTPUT, lit ? 1u : 0u, 7u);   /* steady, PowerAnalyzer orange */
    }
    schedule(now);
    if (s_link == Link::Up && now - s_lastRx > CFG_PANEL_LOST_MS) {
        lost(now);
    }
}

PA_COLD bool up() { return s_link == Link::Up; }

PA_COLD bool epochNow(uint32_t &epoch)
{
    if (!s_epochOk) {
        return false;
    }
    epoch = s_epoch + (millis() - s_epochMs) / 1000u;
    return true;
}

PA_COLD void setEpoch(uint32_t epoch)
{
    s_setEpoch = epoch;
    s_pend |= WRtcSet;
}

PA_COLD void setBacklight(uint8_t percent)
{
    s_bl    = percent > 100u ? 100u : percent;
    s_blSet = true;
    s_pend |= WBl;
}

PA_COLD void saveBacklight(uint8_t percent)
{
    setBacklight(percent);
    s_set.bl = (uint8_t)(s_bl + 1u);
    changed(WBl);
}

PA_COLD void factory()
{
    s_set     = kSetDef;
    s_saveDue = true;   /* the panel itself gets them after the restart */
}
PA_COLD bool saving() { return s_saveDue; }
/* STATE 4 once: a firmware swap comes, no frame for some 10 s; the panel keeps the screen lit */
PA_COLD void swapSoon(bool on)
{
    s_state = on ? 4u : 1u;
    s_pend |= WState;
}

PA_COLD bool told() { return (s_pend & WState) == 0u || s_link != Link::Up; }

PA_COLD void goingDown()
{
    s_state = 2u;
    s_pend |= WState;
}
PA_COLD bool saved() { return s_setRec.res == Store::Ok; }

PA_COLD Look look() { return {s_set.theme, s_set.bright, s_set.volume, s_set.fan}; }

PA_COLD uint8_t backlight() { return s_blSet ? s_bl : CFG_PANEL_BL_DEF; }

PA_COLD void setLed(uint8_t idx, uint8_t mode, uint8_t colour)
{
    if (idx < CFG_PANEL_LEDS) {
        s_led[idx] = (uint8_t)((mode << 4) | (colour & 15u));
        s_ledSet   = true;
        s_pend |= WLed;
    }
}

PA_COLD void setTheme(uint8_t id)
{
    if (id < CFG_PANEL_THEMES) {
        s_set.theme = id;
        changed(WTheme);
    }
}

PA_COLD void setThemeCustom(uint8_t fx, uint32_t rgbA, uint32_t rgbB, uint16_t periodMs)
{
    if (fx >= CFG_PANEL_FX || periodMs < CFG_PANEL_PERIOD_MIN_MS || periodMs > CFG_PANEL_PERIOD_MAX_MS) {
        return;
    }
    s_set.theme    = CFG_PANEL_THEME_CUSTOM;
    s_set.fx       = fx;
    s_set.periodMs = periodMs;
    for (uint8_t i = 0; i < 3u; i++) {
        s_set.a[i] = (uint8_t)(rgbA >> (16u - 8u * i));
        s_set.b[i] = (uint8_t)(rgbB >> (16u - 8u * i));
    }
    changed(WTheme);
}

PA_COLD void setLedBright(uint8_t level)
{
    s_set.bright = level;
    changed(WBright);
}

PA_COLD void setVolume(uint8_t volume)
{
    s_set.volume = volume;
    s_set.volSet = 1u;
    changed(WBuzzer);
}

PA_COLD void setFan(uint8_t mode)
{
    s_set.fan = mode > 100u ? (uint8_t)CFG_PANEL_FAN_AUTO : mode;
    changed(WFan);
}

PA_COLD void sound(uint8_t kind, uint16_t n, uint16_t ms)
{
    s_sound[0] = kind;
    s_sound[1] = (uint8_t)n;
    s_sound[2] = (uint8_t)(n >> 8);
    s_sound[3] = (uint8_t)ms;
    s_sound[4] = (uint8_t)(ms >> 8);
    s_pend |= WSound;
}

PA_COLD bool status(Status &s)
{
    s = s_st;
    return s_stOk;
}

PA_COLD bool update(bool badCrc)
{
    if (!s_open || s_upd != Upd::Off) {
        return false;
    }
    s_badCrc    = badCrc;
    s_updAsked  = false;
    s_updAt     = millis();
    s_updPollAt = s_updAt - CFG_PANEL_UPD_POLL_MS;
    s_updOff = s_imgLen = 0u;
    s_img               = nullptr;
    s_upd               = Upd::File;
    return true;
}

PA_COLD void resumeArm(bool chargers)
{
    s_resOp  = chargers ? 2u : 1u;
    s_resTry = 0u;
    if (s_link != Link::Up || s_upd >= Upd::Update) {
        s_res = Resume::NoAnswer;
        return;
    }
    s_res = Resume::Asked;
    s_pend |= WResume;
}

PA_COLD void resumeForget()
{
    if (s_res == Resume::Armed || s_res == Resume::Asked) {
        s_resOp = 0u;
        s_pend |= WResume;
    }
    s_res = Resume::Idle;
}

Resume resume() { return s_res; }

PA_COLD bool updating() { return s_upd != Upd::Off; }

PA_COLD uint8_t updateState(const char *&why, uint8_t &pct)
{
    pct = g_mailbox.panel.upd_pct;
    if (s_upd != Upd::Off) {
        return 0u;
    }
    why = s_updRes == 3u ? s_updWhy : "stopped";
    return s_updRes == 1u ? 1u : 2u;
}

PA_COLD void version(char out[8])
{
    uint8_t n = 0u;
    if (s_link == Link::Up) {
        for (uint8_t k = 0u; k < 3u; k++) {   /* 0 to 99 each */
            const uint8_t v = k == 0u ? s_info.fwMaj : k == 1u ? s_info.fwMin : s_info.fwPat;
            if (v > 99u || n > 4u) {
                break;
            }
            if (k != 0u) {
                out[n++] = '.';
            }
            if (v >= 10u) {
                out[n++] = (char)('0' + v / 10u % 10u);
            }
            out[n++] = (char)('0' + v % 10u);
        }
    }
    out[n] = '\0';
}

PA_COLD void keyTest(uint8_t kind, uint8_t id, int8_t val) { push(kind, id, val); }

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"panel", "panel [led|bl|rtc|theme|bright|vol|fan|sound|update|loop|raw]", cmdPanel},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace PanelLink
