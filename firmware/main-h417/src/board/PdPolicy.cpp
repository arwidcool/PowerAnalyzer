/* board/PdPolicy.cpp - see PdPolicy.h. No registers, no clock of its own: every call brings the time. Flash (PA_COLD). */
#include "board/PdPolicy.h"

#include "pa_cold.h"

using namespace pd;

static_assert((CFG_PD_RXQ & (CFG_PD_RXQ - 1u)) == 0u, "queue: a power of 2");
static_assert(CFG_PD_PPS_REFRESH_MS + CFG_PD_PPS_TXNG_MAX_MS + CFG_PD_FAILS * (CFG_PD_AGAIN_MS + CFG_PD_PS_TRANS_MS) <= 10000u,
              "PPS: every try of a refresh inside tPPSRequest, 10 s");

constexpr uint32_t kNeedMw = CFG_PD_MV / 1000u * CFG_PD_MA;   /* 21 V 3 A: 63 W */

/* ================= messages ================= */

PA_COLD void PdLink::reset()
{
    awaitGc = false;
    gotGc   = false;
    out     = Idle;
    id      = 0u;
}

PA_COLD void PdLink::drop()
{
    if (out == Sent) {
        id = (uint8_t)((id + 1u) & 7u);   /* the charger may have it: that number is used up */
    }
    awaitGc = false;
    gotGc   = false;
    out     = Idle;
}

PA_COLD void PdLink::put(uint8_t type, uint8_t ndo, const uint32_t *obj, uint8_t moreRounds)
{
    drop();
    const uint16_t h = (uint16_t)(((uint16_t)ndo << 12) | ((uint16_t)id << 9) | ((uint16_t)rev << 6) | type);   /* sink, UFP */
    buf[0] = (uint8_t)h;
    buf[1] = (uint8_t)(h >> 8);
    if (ndo != 0u) {
        memcpy(&buf[2], obj, (size_t)ndo * 4u);
    }
    len      = (uint8_t)(2u + ndo * 4u);
    tries    = 0u;
    rounds   = 0u;
    roundMax = moreRounds;
    out      = Queued;
}

PA_COLD void PdLink::implicit()
{
    if (out == Sent || (out == Queued && (tries != 0u || rounds != 0u))) {
        id      = (uint8_t)((id + 1u) & 7u);
        awaitGc = false;
        gotGc   = false;
        out     = Idle;
        nImplicit++;
    }
}

PA_COLD void PdLink::poll(uint32_t us)
{
    if (out != Sent) {
        return;
    }
    if (!gotGc) {
        const uint32_t end = endUs;
        if (!awaitGc || us - end <= CFG_PD_GC_WAIT_US || us - end > 0x80000000u) {
            return;
        }
        awaitGc = false;
    }
    if (gotGc) {
        gotGc = false;
        id    = (uint8_t)((id + 1u) & 7u);
        out   = Done;
        return;
    }
    if (tries < (rev >= kRev3 ? CFG_PD_RETRIES : CFG_PD_RETRIES + 1u)) {   /* nRetryCount: 2, PD2 3 */
        tries++;
        out = Queued;
    } else if (rounds < roundMax) {
        rounds++;
        tries = 0u;
        out   = Queued;   /* same MessageID: the charger drops it if it has it */
    } else {
        id  = (uint8_t)((id + 1u) & 7u);
        out = Failed;
        nTxFail++;
    }
}

/* ================= trace ================= */

PA_COLD void PdPolicy::rec(uint8_t kind, uint16_t hdr, uint32_t obj, uint8_t tries, uint32_t ms)
{
    constexpr uint16_t half = CFG_PD_TRACE / 2u;
    uint16_t at;
    if (m_nRec < CFG_PD_TRACE) {
        at = m_nRec++;
    } else {
        at      = (uint16_t)(half + m_recAt);
        m_recAt = (uint16_t)((m_recAt + 1u) % half);
    }
    m_rec[at] = Rec{ms - m_t0, obj, hdr, kind, tries};
}

PA_COLD const PdPolicy::Rec &PdPolicy::record(uint16_t i) const
{
    constexpr uint16_t half = CFG_PD_TRACE / 2u;
    return i < half ? m_rec[i] : m_rec[half + (i - half + m_recAt) % half];
}

/* ================= plug ================= */

PA_COLD void PdPolicy::enter(St s, uint32_t ms, uint32_t timeout)
{
    m_st    = s;
    m_since = ms;
    m_limit = timeout;
}

PA_COLD void PdPolicy::lose(uint8_t why)
{
    m_ok  = false;
    m_why = why;
}

PA_COLD void PdPolicy::attach(uint32_t ms)
{
    m_t0  = ms;
    m_nRec = m_recAt = 0u;
    rec(T_ATTACH, 0u, 0u, 0u, ms);
    m_l.reset();
    m_l.rev  = kRev3;   /* the first word decides: a PD3 charger that sees PD2 may keep its PPS offers back */
    m_l.hold = true;
    m_wantArm = m_askArm = m_manual = m_tried = m_asked = false;
    m_quiet = 0u;
    m_heard = m_have = m_stand = m_wantHard = m_txAsk = m_late = false;
    m_rpAsk = true;
    m_pick = m_npdo = m_fail = m_waits = m_rejects = m_hards = m_softs = m_skip = 0u;
    m_rp      = RP_NONE;
    m_saidWhy = W_NONE;
    m_nextIn  = 0u;
    lose(W_NO_PD);
    m_mv = 5000u;
    m_ma = 0u;
    enter(St::Listen, ms, CFG_PD_WAIT_CAPS_MS);
}

PA_COLD void PdPolicy::detach(uint32_t ms)
{
    if (m_st != St::Off) {
        rec(T_DETACH, 0u, 0u, 0u, ms);
    }
    m_l.reset();
    m_l.hold = false;
    m_wantArm = m_askArm = m_asked = false;
    m_npdo = m_pick = 0u;
    m_have = m_stand = m_wantHard = m_rpAsk = m_late = false;
    lose(W_NO_PD);
    m_mv = m_ma = 0u;
    enter(St::Off, ms, 0u);
}

PA_COLD void PdPolicy::hardIn(uint32_t ms)
{
    if (m_st == St::Off) {
        return;
    }
    n.hardIn++;
    rec(T_HARD_IN, 0u, 0u, 0u, ms);
    m_ev |= EV_HARD_IN;
    m_l.reset();
    m_l.rev = kRev3;
    m_have = m_stand = m_wantHard = m_late = false;
    m_pick = 0u;   /* the offers stay: the same ones again keep what was learned */
    m_waits = 0u;
    lose(W_HARD_RESET);
    m_mv = 5000u, m_ma = 0u;
    enter(St::Hard, ms, CFG_PD_HR_RECOVER_MS);
}

PA_COLD void PdPolicy::askHard(uint32_t ms)
{
    if (m_st == St::Off) {
        return;
    }
    if (!m_cut) {
        m_manual = true;
        ask(ms);
        return;
    }
    lose(W_HARD_RESET);
    m_wantHard = true;
    enter(St::Hard, ms, CFG_PD_HR_RECOVER_MS);
}

PA_COLD void PdPolicy::ask(uint32_t ms)
{
    m_wantArm = m_askArm = true;
    m_armMs   = ms;
}

/* The panel's answer. No promise, no Hard Reset: we stay on, on 5 V. */
PA_COLD void PdPolicy::armed(uint32_t ms, uint8_t arm)
{
    if (m_heard && !m_manual) {
        m_wantArm = false;   /* it speaks after all */
        m_forget  = true;
    } else if (arm == 1u && !m_manual) {
        m_wantArm = false;
        m_asked   = true;   /* gentler first: some chargers answer though they stopped offering. If this one cuts VBUS for it, the panel is ready */
        n.getCap++;
        m_l.put(C_GET_SRC_CAP, 0u, nullptr);
        enter(St::Listen, ms, CFG_PD_WAIT_CAPS_MS);
    } else if (arm == 1u) {
        m_wantArm = m_manual = false;
        lose(m_heard ? (uint8_t)W_HARD_RESET : (uint8_t)W_NO_PD);
        m_wantHard = true;
        enter(St::Hard, ms, CFG_PD_HR_RECOVER_MS);
    } else if (arm == 2u || ms - m_armMs >= CFG_PD_ARM_MS) {
        m_wantArm = m_manual = false;
        m_forget  = arm != 2u;
        n.armNo++;
        m_ev |= EV_NO_ARM;
    }
}

PA_COLD void PdPolicy::hardSent(uint32_t ms)
{
    if (!m_wantHard) {
        return;
    }
    n.hardOut++;
    m_hards++;
    rec(T_HARD_OUT, 0u, 0u, 0u, ms);
    m_ev |= EV_HARD_OUT;
    m_wantHard = false;
    m_l.reset();
    m_l.rev = kRev3;
    m_have = m_stand = m_late = false;
    m_pick = 0u;
    m_mv = 5000u, m_ma = 0u;
    enter(St::Hard, ms, CFG_PD_HR_RECOVER_MS);
}

/* ================= offers ================= */

PA_COLD uint8_t PdPolicy::choose(const uint32_t *pdo, uint8_t npdo, uint8_t skip, bool &pps, uint16_t &mv, uint8_t &why)
{
    uint8_t  fixed21 = 0u, pps21 = 0u, fixed20 = 0u;
    bool     has = false, weak = false;
    uint32_t maxMw = 0u;   /* the largest fixed offer: the charger's rated power, or what the cable lets through */
    pps = false;
    mv  = 0u;
    for (uint8_t i = 0; i < npdo; i++) {
        const uint32_t p = pdo[i];
        if ((p >> 30) == 0u) {
            const uint32_t mw = ((p >> 10) & 0x3FFu) * 50u * ((p & 0x3FFu) * 10u) / 1000u;
            maxMw = mw > maxMw ? mw : maxMw;
        }
    }
    for (uint8_t i = 0; i < npdo; i++) {
        const uint32_t p   = pdo[i];
        const uint8_t  pos = (uint8_t)(i + 1u);
        const bool     no  = ((skip >> i) & 1u) != 0u;
        if ((p >> 30) == 0u) {
            const uint32_t v = ((p >> 10) & 0x3FFu) * 50u;
            if (v != CFG_PD_MV && v != CFG_PD_LOW_MV) {
                continue;
            }
            has = true;
            uint8_t &to = v == CFG_PD_MV ? fixed21 : fixed20;
            if ((p & 0x3FFu) * 10u >= CFG_PD_MA && to == 0u && !no) {
                to = pos;
            }
        } else if ((p >> 28) == 0xCu) {   /* 11 00: PPS. 11 01 and 11 10 are AVS, other fields (IronOS 1906) */
            const uint32_t maxMv = ((p >> 17) & 0xFFu) * 100u, minMv = ((p >> 8) & 0xFFu) * 100u;
            if (minMv > CFG_PD_MV || CFG_PD_MV > maxMv) {
                continue;
            }
            has = true;
            if ((p & 0x7Fu) * 50u < CFG_PD_MA) {
                continue;
            }
            /* Bit 27, PPS Power Limited: the current goes down where the rated power ends, so 3 A at 21 V needs 63 W. The
             * largest fixed offer tells: 20 V 3 A, 60 W, is no proof of 63, and then it is itself what we take. */
            if ((p & (1u << 27)) != 0u && maxMw < kNeedMw) {
                weak = true;
            } else if (pps21 == 0u && !no) {
                pps21 = pos;
            }
        }
    }
    why = W_NONE;
    if (fixed21 != 0u) {
        mv = CFG_PD_MV;
        return fixed21;
    }
    if (pps21 != 0u) {
        mv  = CFG_PD_MV;
        pps = true;
        return pps21;
    }
    if (fixed20 != 0u) {
        mv = CFG_PD_LOW_MV;
        return fixed20;
    }
    why = weak ? W_PPS_POWER : has ? W_LOW_I : W_NO_21V;
    return 0u;
}

PA_COLD void PdPolicy::refuse(uint8_t why)
{
    lose(why);   /* the output is off before the request for 5 V goes out */
    m_pick = 0u;
    n.refused++;
    if (m_saidWhy != why) {   /* chargers that repeat their offers: said once */
        m_saidWhy = why;
        m_ev |= EV_REFUSED;
    }
}

PA_COLD bool PdPolicy::pickNow()
{
    uint8_t why;
    m_pick = choose(m_pdo, m_npdo, m_skip, m_pps, m_pickMv, why);
    return m_pick != 0u;
}

PA_COLD void PdPolicy::onCaps(const Msg &m, uint32_t ms)
{
    n.caps++;
    m_l.rev = hRev(m.hdr) >= kRev3 ? kRev3 : kRev2;
    if (hNdo(m.hdr) != m_npdo || memcmp(m_pdo, m.obj, (size_t)m_npdo * 4u) != 0) {
        m_rejects = m_skip = 0u;   /* other offers: what did not work before may do now */
    }
    m_npdo = hNdo(m.hdr);
    memcpy(m_pdo, m.obj, (size_t)m_npdo * 4u);
    m_waits    = 0u;
    m_wantHard = false;
    bool     pps;
    uint16_t mv;
    uint8_t  why;
    if (choose(m_pdo, m_npdo, 0u, pps, mv, why) == 0u) {
        refuse(why);
        request(false, ms);
        return;
    }
    if (!pickNow()) {   /* all of them tried: 5 V first, then again from the start. A charger that starts over comes to rest */
        m_ok = false;
        request(false, ms);
        return;
    }
    if (m_ok && m_pickMv != m_mv) {
        m_ok = false;   /* 20 to 21 V or back: the output is off until the new voltage is there */
    }
    if (!m_ok && m_rejects == 0u) {
        m_why = W_TIMEOUT;   /* until PS_RDY */
    }
    /* A contract at the same voltage stands meanwhile: nothing moves */
    request(true, ms);
}

PA_COLD void PdPolicy::request(bool pick, uint32_t ms)
{
    uint32_t rdo;
    m_forPick = pick && m_pick != 0u;
    if (!m_forPick) {
        /* vSafe5V, object 1, Capability Mismatch */
        uint32_t ma = (m_pdo[0] >> 30) == 0u ? (m_pdo[0] & 0x3FFu) * 10u : CFG_PD_5V_MA;
        ma      = ma > CFG_PD_5V_MA ? CFG_PD_5V_MA : ma;
        rdo     = (1u << 28) | (1u << 26) | (1u << 24) | ((ma / 10u) << 10) | (ma / 10u);
        m_reqMv = 5000u;
        m_reqMa = (uint16_t)ma;
    } else {
        /* position, No USB Suspend. PPS: 20 mV and 50 mA steps. Fixed: operating and maximum current in 10 mA. */
        rdo = ((uint32_t)m_pick << 28) | (1u << 24);
        rdo |= m_pps ? ((CFG_PD_MV / 20u) << 9) | (CFG_PD_MA / 50u) : ((CFG_PD_MA / 10u) << 10) | (CFG_PD_MA / 10u);
        m_reqMv = m_pickMv;
        m_reqMa = CFG_PD_MA;
    }
    n.requests++;
    m_txAsk = false;
    m_l.put(D_REQUEST, 1u, &rdo, CFG_PD_REQ_ROUNDS);   /* unanswered, the charger cuts VBUS after 24 ms: try all of it */
    enter(St::Asked, ms, CFG_PD_SENDER_RESP_MS);
}

/* ================= answers ================= */

PA_COLD void PdPolicy::ready(uint32_t ms, uint32_t next)
{
    m_nextAt = ms;
    m_nextIn = next;
    m_txAsk  = false;
    enter(St::Ready, ms, 0u);
}

PA_COLD void PdPolicy::failed(uint8_t why, uint32_t ms)
{
    if (m_ok) {
        n.refreshFail++;
        if (++m_fail < CFG_PD_FAILS) {
            ready(ms, CFG_PD_AGAIN_MS);   /* the contract stands, the next try is counted */
            return;
        }
    } else if (m_forPick && m_pick != 0u && why == W_TIMEOUT && ++m_fail >= 2u) {
        m_skip = (uint8_t)(m_skip | (1u << (m_pick - 1u)));   /* twice no answer or no PS_RDY: the next best offer */
        m_fail = 0u;
    }
    recover(why, ms);
}

/* No offer or no answer. Env::cut false: VBUS is this board's supply, so no Hard Reset, and nothing at all to a charger
 * that has not spoken (a Soft_Reset made one cut VBUS for 1 s, 26.971). */
PA_COLD void PdPolicy::recover(uint8_t why, uint32_t ms)
{
    lose(why);
    if (m_asked) {
        m_asked    = false;
        m_wantHard = true;
        enter(St::Hard, ms, CFG_PD_HR_RECOVER_MS);
        return;
    }
    if (!m_heard && !m_cut && !m_stand) {
        n.silent++;
        if (!m_tried && ++m_quiet >= CFG_PD_QUIET) {   /* it has given up: only a Hard Reset wakes it */
            m_tried = true;
            ask(ms);
        }
        enter(St::Listen, ms, CFG_PD_WAIT_CAPS_MS);
        return;
    }
    const uint8_t step = m_softs;
    if (m_softs < 255u) {
        m_softs++;
    }
    if (m_stand && step == CFG_PD_STAND_TRIES && m_saidWhy != why) {   /* not got back so far: said once, asked on */
        m_saidWhy = why;
        m_ev |= EV_REFUSED;
        if (!m_heard && !m_tried) {   /* 20 V, and deaf to everything else */
            m_tried = true;
            ask(ms);
        }
    }
    if (m_cut && step >= (m_stand ? CFG_PD_STAND_TRIES : 2u) && m_hards < CFG_PD_RESETS) {
        m_wantHard = true;   /* the PHY sends it, hardSent() goes on */
        enter(St::Hard, ms, CFG_PD_HR_RECOVER_MS);
        return;
    }
    if ((step & 1u) != 0u) {
        n.softOut++;
        m_l.reset();
        m_l.put(C_SOFT_RESET, 0u, nullptr);
        enter(St::Soft, ms, CFG_PD_SENDER_RESP_MS);
        return;
    }
    n.getCap++;
    m_l.put(C_GET_SRC_CAP, 0u, nullptr);
    enter(St::Listen, ms, step < CFG_PD_FAST_TRIES ? CFG_PD_WAIT_CAPS_MS : CFG_PD_SLOW_MS);
}

/* The charger answers: our message is with it, its GoodCRC or not */
PA_COLD void PdPolicy::answered(uint32_t ms)
{
    if (m_l.busy()) {
        uint32_t o = 0u;
        memcpy(&o, &m_l.buf[2], 4u);
        rec(T_TX, (uint16_t)(m_l.buf[0] | (m_l.buf[1] << 8)), o, 0x80u, ms);
        m_l.implicit();
    }
}

PA_COLD void PdPolicy::unsupported()
{
    if (m_st != St::Ready && m_st != St::Listen) {
        n.odd++;   /* in the middle of a request: not worth breaking it off */
        return;
    }
    if (m_l.busy()) {
        n.odd++;
        return;
    }
    m_l.put(m_l.rev >= kRev3 ? C_NOT_SUPPORTED : C_REJECT, 0u, nullptr);
}

PA_COLD void PdPolicy::onMsg(const Msg &m, uint32_t ms)
{
    const uint16_t h    = m.hdr;
    const uint8_t  type = hType(h);
    rec(T_RX, h, m.obj[0], 0u, m.ms);
    m_heard = true;
    m_late  = false;
    if (hExt(h)) {
        const uint16_t x    = (uint16_t)m.obj[0];   /* 15 chunked, 14:11 chunk, 10 request, 8:0 size */
        const uint16_t size = x & 0x1FFu;
        if ((x & 0x8000u) != 0u && size > 26u) {
            m_late   = true;   /* more chunks would follow: refused after tChunkingNotSupported */
            m_lateMs = ms;
            return;
        }
        unsupported();
        return;
    }
    if (hNdo(h) != 0u) {
        switch (type) {
        case D_SRC_CAP: onCaps(m, ms); return;
        case D_BIST: return;   /* test mode: GoodCRC is all it wants */
        case D_VDM:
            /* PD2: ignored. PD3: Not_Supported, but never to an answer (structured, command type not 0) */
            if (m_l.rev >= kRev3 && ((m.obj[0] & 0x8000u) == 0u || (m.obj[0] & 0xC0u) == 0u)) {
                unsupported();
            }
            return;
        default: unsupported(); return;   /* Alert, Battery_Status and the rest */
        }
    }
    switch (type) {
    case C_ACCEPT:
        if (m_st == St::Asked) {
            answered(ms);
            n.accepts++;
            enter(St::Moving, ms, CFG_PD_PS_TRANS_MS);
        } else if (m_st == St::Soft) {
            answered(ms);
            enter(St::Listen, ms, CFG_PD_WAIT_CAPS_MS);
        } else {
            n.odd++;
        }
        return;
    case C_PS_RDY:
        if (m_st != St::Moving) {
            n.odd++;
            return;
        }
        n.ready++;
        m_have = true;
        m_l.hold = false;
        m_fail = m_waits = m_softs = m_hards = 0u;
        m_mv   = m_reqMv;
        m_ma   = m_reqMa;
        if (!m_forPick) {
            const bool any = m_pick != 0u || m_skip != 0u;   /* 21 or 20 V is on offer: asked for again from here */
            ready(ms, any ? (m_rejects > CFG_PD_FAST_TRIES ? CFG_PD_REJECT_SLOW_MS : CFG_PD_REJECT_MS) : 0u);
            return;
        }
        m_rejects = m_skip = 0u;
        if (m_ok) {
            n.refresh++;
        }
        ready(ms, m_pps ? CFG_PD_PPS_REFRESH_MS : 0u);
        m_stand   = false;
        if (!m_ok) {
            m_ok      = true;
            m_why     = W_NONE;
            m_saidWhy = W_NONE;
            m_ev |= EV_CONTRACT;
        }
        return;
    case C_WAIT:
    case C_REJECT:
        if (m_st != St::Asked) {
            n.odd++;
            return;
        }
        answered(ms);
        if (type == C_WAIT) {
            n.waits++;
            if (m_ok) {
                ready(ms, CFG_PD_AGAIN_MS);   /* the contract stands, and the Request has restarted the charger's PPS timer */
                return;
            }
            if (++m_waits < CFG_PD_WAITS) {
                if (m_have) {
                    ready(ms, CFG_PD_SINK_REQ_MS);
                    if (!m_forPick && m_pick == 0u && m_skip == 0u) {
                        m_nextIn = 0u;   /* 5 V is what we have */
                    }
                } else {
                    enter(St::Again, ms, CFG_PD_SINK_REQ_MS);
                }
                return;
            }
            m_waits = 0u;
        } else {
            n.rejects++;
            m_rejects = m_rejects < 255u ? (uint8_t)(m_rejects + 1u) : m_rejects;
        }
        if (!m_forPick) {   /* not even 5 V: we stay on it without a contract, and ask for more again if there was an offer */
            ready(ms, m_pick != 0u || m_skip != 0u ? CFG_PD_REJECT_MS : 0u);
            return;
        }
        if (m_ok && m_rejects < CFG_PD_FAILS && type == C_REJECT) {
            n.refreshFail++;
            ready(ms, CFG_PD_AGAIN_MS);   /* a Reject leaves the contract as it is */
            return;
        }
        lose(type == C_WAIT ? W_WAIT : W_REJECT);
        if (m_saidWhy != m_why) {
            m_saidWhy = m_why;
            m_ev |= EV_REFUSED;
        }
        if (type == C_REJECT) {
            m_skip = (uint8_t)(m_skip | (1u << (m_pick - 1u)));
            if (pickNow()) {
                request(true, ms);   /* the next best offer */
                return;
            }
        }
        request(false, ms);   /* hold 5 V by contract, the rest is asked for again from there */
        return;
    case C_SOFT_RESET:
        n.softIn++;
        m_l.reset();
        m_l.put(C_ACCEPT, 0u, nullptr);
        enter(St::Listen, ms, CFG_PD_WAIT_CAPS_MS);   /* the contract stands, new offers follow */
        return;
    case C_GET_SNK_CAP: {
        if (m_st == St::Asked || m_st == St::Soft) {
            n.odd++;
            return;
        }
        /* 5 V with Higher Capability, 20 V and 21 V 3 A fixed, PD3: 21 V as PPS too */
        const uint32_t snk[4] = {(1u << 28) | (100u << 10) | (CFG_PD_5V_MA / 10u),
                                 ((CFG_PD_LOW_MV / 50u) << 10) | (CFG_PD_MA / 10u), ((CFG_PD_MV / 50u) << 10) | (CFG_PD_MA / 10u),
                                 (0xCu << 28) | ((CFG_PD_MV / 100u) << 17) | ((CFG_PD_MV / 100u) << 8) | (CFG_PD_MA / 50u)};
        m_l.put(D_SNK_CAP, m_l.rev >= kRev3 ? 4u : 3u, snk);
        return;
    }
    case C_NOT_SUPPORTED:
    case C_PING:
    case C_GOTOMIN:   /* only for sinks that offered to give power back */
        return;
    default:
        unsupported();
        return;
    }
}

/* ================= time ================= */

PA_COLD void PdPolicy::onTimeout(uint32_t ms)
{
    switch (m_st) {
    case St::Listen:
        recover(quiet(W_TIMEOUT), ms);
        break;
    case St::Hard:
        m_wantHard = false;
        m_forget   = !m_cut;   /* VBUS stayed: this was no PD charger */
        recover(m_why == W_NONE ? (uint8_t)W_HARD_RESET : m_why, ms);
        break;
    case St::Asked:
    case St::Moving:
        n.timeouts++;
        failed(W_TIMEOUT, ms);
        break;
    case St::Soft:
        n.timeouts++;
        recover(quiet(W_TIMEOUT), ms);
        break;
    case St::Again:
        request(m_forPick, ms);
        break;
    default:
        m_limit = 0u;
        break;
    }
}

/* PD3: a sink starts a message only while Rp says 3.0 A (SinkTxOk). Held at most CFG_PD_PPS_TXNG_MAX_MS, then sent and counted. */
PA_COLD bool PdPolicy::mayStart(uint32_t ms)
{
    if (m_l.busy()) {
        return false;
    }
    if (m_l.rev < kRev3) {
        return true;
    }
    if (!m_txAsk) {
        m_txAsk = m_rpAsk = true;
        m_txAskMs         = ms;
        return false;
    }
    if (!m_rpAsk && m_rp == RP_3A0) {
        m_txAsk = false;
        return true;
    }
    if (ms - m_txAskMs >= CFG_PD_PPS_TXNG_MAX_MS) {
        n.txNg++;
        m_txAsk = m_rpAsk = false;
        return true;
    }
    m_rpAsk = true;
    return false;
}

PA_COLD void PdPolicy::own(uint32_t ms)
{
    if (m_nextIn != 0u && ms - m_nextAt >= m_nextIn && mayStart(ms)) {
        if (m_pick == 0u) {
            m_skip = 0u;   /* once more from the best one */
            (void)pickNow();
        }
        request(true, ms);
    }
}

PA_COLD void PdPolicy::step(uint32_t ms, uint32_t us, const Env &e)
{
    m_l.taskMs = ms;
    if (m_st == St::Off) {
        m_l.tail = m_l.head;
        return;
    }
    m_cut = e.cut;
    m_rp  = e.rp;
    if (e.cut) {
        m_l.hold = false;
    }
    if (e.high && !m_heard && !m_stand && !m_ok && m_st == St::Listen) {
        n.restarts++;
        m_stand = m_have = true;
        m_softs = 1u;                                     /* recover() takes Soft_Reset for odd numbers */
        m_why   = W_RESTART;
        m_mv = m_ma = 0u;                                 /* what was agreed is not known */
        enter(St::Listen, ms, CFG_PD_STAND_MS);
    }
    m_l.poll(us);
    if (m_l.out == PdLink::Done || m_l.out == PdLink::Failed) {
        const bool     bad = m_l.out == PdLink::Failed;
        const uint16_t h   = (uint16_t)(m_l.buf[0] | (m_l.buf[1] << 8));
        uint32_t       o   = 0u;
        memcpy(&o, &m_l.buf[2], 4u);
        rec(bad ? T_TX_FAIL : T_TX, h, hNdo(h) != 0u ? o : 0u, (uint8_t)(m_l.tries + m_l.rounds * 4u), ms);
        m_l.out = PdLink::Idle;
        if (bad && m_l.tail == m_l.head) {   /* an answer that waits in the queue counts more */
            if (m_st == St::Asked) {
                failed(W_TX_FAIL, ms);
            } else if (m_st == St::Soft) {
                recover(quiet(W_TX_FAIL), ms);
            }
            /* a lost reply or question: the other side asks again, or the timer runs out */
        }
    }
    while (m_l.tail != m_l.head) {
        const Msg m = m_l.q[m_l.tail & (CFG_PD_RXQ - 1u)];
        m_l.tail    = (uint8_t)(m_l.tail + 1u);
        onMsg(m, ms);
    }
    if (m_asked && m_heard) {
        m_asked  = false;   /* it answered: no cut */
        m_forget = true;
    }
    if (m_wantArm && !m_askArm) {
        armed(ms, e.arm);
    }
    if (m_late && ms - m_lateMs >= CFG_PD_CHUNK_NS_MS) {
        m_late = false;
        unsupported();
    }
    if (m_limit != 0u && ms - m_since >= m_limit) {
        onTimeout(ms);
    }
    if (m_st == St::Ready) {
        own(ms);
    }
}
