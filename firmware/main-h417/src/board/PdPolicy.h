/*
 * board/PdPolicy.h - the USB-C PD sink without registers: PdLink (messages, GoodCRC, MessageID, retries) and
 * PdPolicy (what to ask for, when, and what to do when the charger does something else). board/UsbPd.cpp feeds both
 * from the USBPD controller, test/pd_test.cpp from simulated chargers.
 *
 * Owner 2026-12-26, "Yes, 20 V too": 21 V 3 A fixed, else PPS that covers 21 V at 3 A, else 20 V 3 A fixed. Never under 3 A, never
 * another voltage. Else 5 V, and why.
 * Rules and their sources: notes/usb-pd-2026-12-26/RESEARCH.md.
 *
 * USB power alone: a Hard Reset cuts this board's own supply. It is sent only with the 24 V input present (Env::cut), or once per plug
 * to a charger that says nothing, and then only after the front panel has promised to switch us on again (Env::arm).
 * Without it nothing is sent before the charger has spoken (26.971), after that Get_Source_Cap, then Soft_Reset.
 * Restarted under a contract (VBUS at 20 V at the first look): Soft_Reset first, it does not care about MessageIDs, and VBUS stays.
 */
#pragma once

#include <stdint.h>
#include <string.h>

#include "board_config.h"

namespace pd {

enum : uint8_t {
    C_GOODCRC = 0x01, C_GOTOMIN = 0x02, C_ACCEPT = 0x03, C_REJECT = 0x04, C_PING = 0x05, C_PS_RDY = 0x06,
    C_GET_SRC_CAP = 0x07, C_GET_SNK_CAP = 0x08, C_WAIT = 0x0C, C_SOFT_RESET = 0x0D, C_NOT_SUPPORTED = 0x10,
    D_SRC_CAP = 0x01, D_REQUEST = 0x02, D_BIST = 0x03, D_SNK_CAP = 0x04, D_VDM = 0x0F,
    X_SRC_CAP_EXT = 0x01,
};
constexpr uint8_t kRev2 = 1u, kRev3 = 2u;

struct Msg {
    uint16_t hdr;
    uint8_t  len;      /* data bytes after the header */
    uint8_t  pad;
    uint32_t ms;       /* when it came */
    uint32_t obj[7];
};

inline uint8_t hType(uint16_t h) { return (uint8_t)(h & 0x1Fu); }
inline uint8_t hNdo(uint16_t h) { return (uint8_t)((h >> 12) & 7u); }
inline uint8_t hId(uint16_t h) { return (uint8_t)((h >> 9) & 7u); }
inline uint8_t hRev(uint16_t h) { return (uint8_t)((h >> 6) & 3u); }
inline bool    hExt(uint16_t h) { return (h & 0x8000u) != 0u; }
inline bool    hIs(uint16_t h, uint8_t ctrl) { return !hExt(h) && hNdo(h) == 0u && hType(h) == ctrl; }

}  // namespace pd

/* ---- messages: rx() and sentEnd() run in the interrupt, the rest in task() ---- */
struct PdLink {
    enum Out : uint8_t { Idle, Queued, Sent, Done, Failed };

    /* interrupt -> task */
    pd::Msg           q[CFG_PD_RXQ] = {};
    volatile uint8_t  head = 0u, tail = 0u;
    volatile bool     awaitGc = false, gotGc = false;
    volatile uint32_t endUs = 0u;                 /* our message left */
    /* task -> interrupt */
    volatile uint8_t  id  = 0u;                   /* MessageID of our message */
    volatile uint8_t  rev = pd::kRev3;
    volatile bool     hold = false;               /* first offer on USB power: GoodCRC only while task() runs */
    volatile uint32_t taskMs = 0u;
    /* interrupt only */
    uint16_t lastHdr = 0u;
    bool     haveLast = false;
    uint32_t lastUs = 0u;
    uint8_t  gc[2] = {0u, 0u};
    /* task only */
    Out     out = Idle;
    uint8_t tries = 0u, rounds = 0u, len = 0u, roundMax = 0u;
    uint8_t buf[30] = {};
    /* counters since the start */
    volatile uint32_t nRx = 0u, nDup = 0u, nFull = 0u, nShort = 0u, nHeld = 0u, nAck = 0u;
    uint32_t          nTx = 0u, nRetry = 0u, nTxFail = 0u, nImplicit = 0u;

    /* A frame with a good CRC. true: send gc[] as GoodCRC. */
    bool rx(const uint8_t *b, uint16_t n, uint32_t us, uint32_t ms)
    {
        const uint16_t h = (uint16_t)(b[0] | (b[1] << 8));
        if (pd::hIs(h, pd::C_GOODCRC)) {
            if (awaitGc && pd::hId(h) == id) {
                awaitGc = false;
                gotGc   = true;
                nAck    = nAck + 1u;
            }
            return false;
        }
        const uint16_t want = (uint16_t)(pd::hNdo(h) * 4u);
        if (n < 6u + want) {   /* the count holds header 2, data, CRC 4 */
            nShort = nShort + 1u;
            return false;
        }
        /* A GoodCRC on an offer promises a Request within 24 ms, or the charger cuts VBUS. The main loop held: no promise,
         * the charger offers again. */
        if (hold && !pd::hExt(h) && want != 0u && pd::hType(h) == pd::D_SRC_CAP && ms - taskMs > CFG_PD_STALL_MS) {
            nHeld = nHeld + 1u;
            return false;
        }
        /* A retry is the same header again within a few ms. The MessageID alone is not enough: chargers start again at 0. */
        const bool dup = haveLast && h == lastHdr && us - lastUs < CFG_PD_DUP_US;
        const bool full = (uint8_t)(head - tail) >= CFG_PD_RXQ;
        if (!dup && full) {
            nFull = nFull + 1u;   /* no GoodCRC: it comes again */
            return false;
        }
        lastHdr = h, lastUs = us, haveLast = true;
        const uint16_t g = (uint16_t)((h & 0x0E00u) | (uint16_t)(pd::kRev2 << 6) | pd::C_GOODCRC);   /* sink, UFP */
        gc[0] = (uint8_t)g, gc[1] = (uint8_t)(g >> 8);
        if (dup) {
            nDup = nDup + 1u;
            return true;
        }
        nRx = nRx + 1u;
        pd::Msg &m = q[head & (CFG_PD_RXQ - 1u)];
        uint16_t k = (uint16_t)(n - 6u);
        if (k > sizeof(m.obj)) {
            k = sizeof(m.obj);
        }
        m.hdr = h, m.len = (uint8_t)k, m.ms = ms;
        memcpy(m.obj, b + 2, k);
        head = (uint8_t)(head + 1u);
        return true;
    }

    void sentEnd(uint32_t us)
    {
        endUs   = us;
        awaitGc = true;
    }

    /* The PHY takes buf[0..len) now. gotGc is cleared first: the answer can only come after this. */
    void sending()
    {
        gotGc = false;
        out   = Sent;
        nTx++;
        if (tries != 0u || rounds != 0u) {
            nRetry++;
        }
    }

    void poll(uint32_t us);                                   /* GoodCRC in, or the next try */
    void put(uint8_t type, uint8_t ndo, const uint32_t *obj, uint8_t moreRounds = 0u);
    void implicit();                                          /* the answer came, its GoodCRC did not */
    void drop();                                              /* our message is not wanted any more */
    void reset();                                             /* MessageIDs and our message */
    bool busy() const { return out == Queued || out == Sent; }
};

class PdPolicy {
public:
    enum class St : uint8_t { Off, Listen, Asked, Again, Moving, Ready, Soft, Hard };
    enum Why : uint8_t {
        W_NONE, W_NO_21V, W_LOW_I, W_NO_PD, W_REJECT, W_TIMEOUT, W_TX_FAIL, W_HARD_RESET, W_DETACH,
        W_PPS_POWER, W_WAIT, W_RESTART, W_COUNT
    };
    enum Rp : uint8_t { RP_NONE, RP_DEF, RP_1A5, RP_3A0 };
    enum Ev : uint8_t { EV_REFUSED = 1u, EV_HARD_IN = 2u, EV_HARD_OUT = 4u, EV_CONTRACT = 8u, EV_NO_ARM = 16u };

    struct Env {
        bool    cut;      /* VBUS may go away: the 24 V input is present */
        uint8_t arm;      /* the panel's word that it switches us on again: 0 not yet, 1 yes, 2 no */
        uint8_t rp;
        bool    high;     /* on USB power, and VBUS is at 20 V or so already: a contract from before our restart */
    };

    /* trace: the first half after the plug stays, the second half is the newest */
    enum Kind : uint8_t { T_RX, T_TX, T_TX_FAIL, T_ATTACH, T_DETACH, T_HARD_IN, T_HARD_OUT, T_STATE };
    struct Rec {
        uint32_t ms, obj;
        uint16_t hdr;
        uint8_t  kind, tries;
    };

    constexpr explicit PdPolicy(PdLink &l) : m_l(l) {}

    void attach(uint32_t ms);
    void detach(uint32_t ms);
    void hardIn(uint32_t ms);           /* Hard Reset from the charger */
    void hardSent(uint32_t ms);         /* ours is out */
    void askHard(uint32_t ms);          /* by hand: the charger starts over, VBUS goes away for about 1 s */
    void step(uint32_t ms, uint32_t us, const Env &e);   /* messages, retries, timers: every ms or when something came */

    bool    ok() const { return m_ok; }
    bool    attached() const { return m_st != St::Off; }
    bool    vbusMayDrop() const { return m_st == St::Hard; }
    bool    wantHard() const { return m_wantHard; }
    bool    takeArm() { const bool a = m_askArm; m_askArm = false; return a; }         /* ask the panel now */
    bool    takeForget() { const bool a = m_forget; m_forget = false; return a; }      /* the cut did not come */
    bool    wantRp() const { return m_rpAsk; }
    void    rpRead() { m_rpAsk = false; }
    bool    spoken() const { return m_heard; }
    bool    standing() const { return m_stand && !m_ok; }   /* VBUS is up from before our restart, the contract is being got back */
    uint8_t events() { const uint8_t e = m_ev; m_ev = 0u; return e; }

    /* for `pd` */
    St       state() const { return m_st; }
    uint8_t  why() const { return m_why; }
    uint8_t  offers() const { return m_npdo; }
    uint32_t offer(uint8_t i) const { return m_pdo[i]; }
    uint8_t  pick() const { return m_pick; }
    bool     pickPps() const { return m_pps; }
    uint16_t mv() const { return m_mv; }
    uint16_t ma() const { return m_ma; }
    uint16_t records() const { return m_nRec; }
    const Rec &record(uint16_t i) const;   /* 0 = oldest kept */
    uint32_t startMs() const { return m_t0; }

    struct Counts {
        uint32_t caps, requests, accepts, rejects, waits, ready, softIn, softOut, restarts, armNo, hardIn, hardOut, getCap, timeouts, odd, refused,
            refresh, refreshFail, txNg, silent;
    };
    Counts n = {};

    /* The choice from a set of offers: position from 1 and its voltage, 0 = refused with why. skip: bit i, offer i+1 did not work */
    static uint8_t choose(const uint32_t *pdo, uint8_t npdo, uint8_t skip, bool &pps, uint16_t &mv, uint8_t &why);

private:
    void enter(St s, uint32_t ms, uint32_t timeout);
    void lose(uint8_t why);
    void refuse(uint8_t why);
    void onMsg(const pd::Msg &m, uint32_t ms);
    void onCaps(const pd::Msg &m, uint32_t ms);
    bool pickNow();                          /* m_pick from the offers less the ones that did not work */
    void request(bool pick, uint32_t ms);
    void failed(uint8_t why, uint32_t ms);   /* a request got no answer or no PS_RDY */
    void recover(uint8_t why, uint32_t ms);
    void ask(uint32_t ms);                   /* the panel, before a Hard Reset on USB power */
    void armed(uint32_t ms, uint8_t arm);
    uint8_t quiet(uint8_t why) const { return m_heard ? why : m_stand ? (uint8_t)W_RESTART : (uint8_t)W_NO_PD; }
    void ready(uint32_t ms, uint32_t next);
    void answered(uint32_t ms);
    void unsupported();
    void onTimeout(uint32_t ms);
    void own(uint32_t ms);                   /* messages this side starts, in Ready */
    bool mayStart(uint32_t ms);              /* PD3: only at SinkTxOk */
    void rec(uint8_t kind, uint16_t hdr, uint32_t obj, uint8_t tries, uint32_t ms);

    PdLink  &m_l;
    St       m_st = St::Off;
    uint8_t  m_why = W_NO_PD, m_saidWhy = W_NONE;
    bool     m_ok = false;
    bool     m_have = false;      /* an explicit contract of any kind */
    bool     m_forPick = false;   /* the request under way asks for the pick, not for 5 V */
    bool     m_heard = false;     /* the charger has sent something since the plug */
    bool     m_stand = false;
    bool     m_wantArm = false, m_askArm = false, m_forget = false, m_manual = false;
    bool     m_asked = false;     /* the panel is ready, Get_Source_Cap is out: no offer by the end of this listening time, Hard Reset */
    bool     m_tried = false;     /* the one Hard Reset on USB power of this plug, done or refused */
    uint8_t  m_quiet = 0u;        /* listening times without a word */
    uint32_t m_armMs = 0u;
    bool     m_wantHard = false, m_rpAsk = false, m_txAsk = false, m_cut = false;
    bool     m_pps = false;
    uint8_t  m_pick = 0u, m_npdo = 0u, m_fail = 0u, m_waits = 0u, m_rejects = 0u, m_hards = 0u, m_softs = 0u, m_ev = 0u;
    uint8_t  m_skip = 0u;                    /* offers the charger rejected or never delivered */
    uint8_t  m_rp = RP_NONE;
    uint16_t m_mv = 0u, m_ma = 0u, m_reqMv = 0u, m_reqMa = 0u, m_pickMv = 0u;
    uint32_t m_pdo[7] = {};
    uint32_t m_since = 0u, m_limit = 0u;     /* state timer, 0 = none */
    uint32_t m_nextAt = 0u, m_nextIn = 0u;   /* Ready: our next request, 0 = none */
    uint32_t m_txAskMs = 0u, m_lateMs = 0u, m_t0 = 0u;
    bool     m_late = false;                 /* a chunked message to be refused after a while */
    Rec      m_rec[CFG_PD_TRACE] = {};
    uint16_t m_nRec = 0u;                    /* kept, up to CFG_PD_TRACE */
    uint16_t m_recAt = 0u;                   /* newest half: next place */
};
