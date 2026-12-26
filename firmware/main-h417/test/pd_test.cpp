/* pd_test.cpp - board/PdPolicy against simulated chargers: the real PdLink and PdPolicy, a wire with lost and broken messages, and a
 * charger model with its own MessageIDs, retries, timers and VBUS, and the front panel with its real resume_rule.h: on USB power a
 * cut takes both boards down, and only the panel's mark brings them back. Host only, times in us.
 * pd_test [runs]   random runs, 1500 without a number. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <deque>
#include <functional>
#include <new>
#include <string>
#include <vector>

#include "../../front-panel-v203/include/resume_rule.h"
#include "../src/board/PdPolicy.cpp"

using namespace pd;

namespace {

struct Rng {
    uint32_t s;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    double   u() { return (double)next() / 4294967296.0; }
    uint32_t in(uint32_t a, uint32_t b) { return a + next() % (b - a + 1u); }
};

uint32_t fixedPdo(uint32_t mv, uint32_t ma) { return ((mv / 50u) << 10) | (ma / 10u); }
uint32_t ppsPdo(uint32_t lo, uint32_t hi, uint32_t ma, bool limited = false)
{
    return (0xCu << 28) | (limited ? 1u << 27 : 0u) | ((hi / 100u) << 17) | ((lo / 100u) << 8) | (ma / 50u);
}

struct Frame {
    uint8_t  b[40];
    uint16_t len;   /* header and data */
    bool     fromSink, hard, cable;
    uint64_t end;
    bool     bad;
};

uint32_t wireUs(uint16_t len) { return (64u + 20u + (len + 4u) * 10u + 5u) * 10u / 3u; }

/* ---- the charger ---- */
struct Profile {
    std::string           name;
    std::vector<uint32_t> pdo;
    uint8_t  rev        = kRev3;
    uint32_t firstMs    = 150, capsMs = 150, nCaps = 50;   /* tTypeCSendSourceCap, nCapsCount */
    uint32_t senderMs   = 27;                              /* no Request by then: Hard Reset */
    uint32_t acceptMs   = 3, psMs = 120, replyMs = 3;
    int      waits = 0, rejects = 0;                       /* answers before it accepts 21 V, -1 = for ever */
    bool     strict = false;                               /* after a Reject without contract: Soft_Reset to any Request */
    enum { SOFT_OK, SOFT_HARD, SOFT_MUTE, SOFT_NO_CAPS } soft = SOFT_OK;
    bool     getCapWhenDead = false, getCap = true;
    bool     sameId     = false;                           /* MessageID back to 0 for every offer */
    bool     idAfterSoft = true;
    uint32_t ppsMs      = 12000;
    bool     ngRp       = false;                           /* never SinkTxOk */
    uint32_t pd = 3;
    std::function<void(struct Sim &, uint64_t)> script;
    /* what must come out */
    bool     ok = true;
    uint8_t  why = PdPolicy::W_NONE;
    uint32_t mv  = 21000;                                  /* the contract it must end with */
    int      rejectPps = 0;                                /* PPS always rejected, or accepted and never ready */
    bool     ppsHangs  = false;
    int      cutsMax = 0;                                  /* power cuts allowed without 24 V */
    bool     needCut = false;                              /* comes up only with the 24 V input */
    bool     mute = false;                                 /* no PD at all */
    uint32_t ms = 6000;
};

struct Sim {
    const Profile &p;
    Rng            r;
    bool           barrel;
    double         loss = 0.0;         /* per frame */
    uint64_t       lossUntil = 0;
    uint64_t       now = 0;

    /* wire */
    std::vector<Frame> air;

    /* sink */
    PdLink   link;
    PdPolicy pol{link};
    bool     sinkOn = false, sinkTx = false, gcDue = false, sinkOurs = false, sinkHard = false, hrIn = false, hrOut = false;
    uint64_t gcAt = 0, passAt = 0, busUs = 0, onAt = 0, attachAt = 0, rpAt = 0;
    uint8_t  gcb[2] = {0, 0}, rp = 0;
    uint32_t lastMs = 0, passUs = 200;
    uint64_t stallAt = 0, stallUs = 0;
    int      cuts = 0, starts = 0;
    bool     plugged = true;

    /* front panel */
    ResumeRule::Nv nv = {};
    bool     panelNew = true, panelAnswers = true, rtcRuns = true;
    bool     panelDeciding = false;
    uint64_t panelAt = 0, armAt = 0, bounceAt = 0;
    uint8_t  armOp = 0, armState = 0;      /* 0 asked or idle, 1 armed, 2 no */
    int      resumesDone = 0, refusedArms = 0;
    uint32_t rtc() const { return 1700000000u + (uint32_t)((now + rtcFrac) / 1000000u); }
    uint32_t rtcFrac = 0;
    uint64_t outAt = 0;

    /* charger */
    enum class C { Off, Caps, WaitReq, Accept, Supply, Ready, Dead, WaitNew, SoftWait } c = C::Off;
    std::vector<uint32_t> offers;
    uint64_t cutAt = 0;
    uint64_t capsAt = 0, reqBy = 0, nextAt = 0, vbusOnAt = 0, ppsBy = 0, ccHiAt = 0;
    uint32_t capsLeft = 0;
    uint8_t  srcId = 0, srcRev = kRev3;
    bool     vbus = false, srcBusy = false, srcTxOn = false, srcHard = false, explicitC = false, srcGcDue = false;
    uint64_t srcGcAt = 0, srcEnd = 0, srcStart = 0;
    uint8_t  srcGc[2] = {0, 0}, srcTry = 0;
    int      haveId = -1;
    Frame    srcF = {};
    std::deque<Frame> srcQ;
    std::function<void(bool)> srcDone;
    uint32_t mv = 0, ma = 0, newMv = 0, newMa = 0;
    bool     newPps = false, isPps = false;
    int      waits, rejects;
    int      hardByCharger = 0, reqs = 0, ns = 0, softs = 0, expired = 0;
    uint64_t badSince = 0;
    uint64_t okAt = 0;
    int      drops = 0;                /* contract seen to go away */
    bool     wasOk = false;
    std::string err;

    Sim(const Profile &pr, uint32_t seed, bool barrel24) : p(pr), r{seed | 1u}, barrel(barrel24)
    {
        waits   = pr.waits;
        rejects = pr.rejects;
        offers  = pr.pdo;
        vbusOn(1000);
    }

    uint32_t ms() const { return (uint32_t)(now / 1000u); }

    /* ---- wire ---- */
    void send(bool fromSink, const uint8_t *b, uint16_t len, bool hard, bool cable = false)
    {
        Frame f = {};
        if (len != 0u) {
            memcpy(f.b, b, len);
        }
        f.len      = len;
        f.fromSink = fromSink;
        f.hard     = hard;
        f.cable    = cable;
        f.end      = now + (hard || cable ? 300u : wireUs(len));
        f.bad      = !hard && now < lossUntil && r.u() < loss;
        for (Frame &o : air) {
            o.bad = f.bad = true;   /* both talk: both broken */
        }
        air.push_back(f);
    }

    /* ---- charger ---- */
    void vbusOn(uint64_t in)
    {
        c        = C::Off;
        vbus     = false;
        vbusOnAt = now + in;
        mv = ma = 0;
        explicitC = false;
        srcReset();
    }
    void srcReset()
    {
        srcQ.clear();
        srcBusy = srcTxOn = false;
        srcEnd  = 0;
        srcDone = nullptr;
        srcId   = 0;
        haveId  = -1;
        srcGcDue = false;
    }
    void hardReset(bool ours)   /* true: the charger's own */
    {
        if (ours) {
            hardByCharger++;
            send(false, nullptr, 0, true);
        }
        srcReset();
        c         = C::Off;
        explicitC = false;
        isPps     = false;
        cutAt     = cutAt == 0 ? now + 25000u : cutAt;   /* tPSHardReset: VBUS stays that long */
    }
    void cut()
    {
        cutAt    = 0;
        vbus     = false;      /* tSafe0V, then tSrcRecover */
        mv = ma = 0;
        vbusOnAt = now + 900000u;
        if (!barrel) {
            panelDown();
        }
    }
    void panelDown()   /* both boards without supply */
    {
        cuts += sinkOn;
        sinkOn        = false;
        panelDeciding = false;
        armAt = onAt = 0;
        pol.detach(ms());
        link.tail = link.head;
    }
    void panelPowerOn() { panelAt = now + 50000u; panelDeciding = true; }
    /* RESUME and its answer, about 0.2 ms on the wire */
    void askPanel(uint8_t op)
    {
        armOp    = op;
        armState = 0;
        armAt    = now + r.in(150u, 1500u);
        if (!panelNew || !panelAnswers) {
            armAt = now + 150000u;   /* three tries */
        }
    }
    void panelTask()
    {
        if (armAt != 0 && now >= armAt) {
            armAt = 0;
            if (!panelNew || !panelAnswers) {
                armState = 2;
            } else {
                const ResumeRule::Answer a = ResumeRule::arm(nv, armOp, sinkOn, rtcRuns, rtc());
                armState = a == ResumeRule::Armed ? 1 : 2;
                refusedArms += a != ResumeRule::Armed && armOp != 0;
            }
        }
        if (!barrel && bounceAt != 0 && now >= bounceAt && panelDeciding) {   /* the plug's voltage bounces while the panel starts */
            bounceAt = 0;
            panelPowerOn();
        }
        if (panelDeciding && vbus && panelNew && now >= panelAt && (now - panelAt) % 1000u < 25u) {
            const ResumeRule::Decision d = ResumeRule::decide(nv, true, rtcRuns ? ResumeRule::Running : now > panelAt + 1000000u ? ResumeRule::Dead : ResumeRule::Starting,
                                                              rtc(), now >= panelAt + 100000u);
            if (d != ResumeRule::Wait) {
                panelDeciding = false;
            }
            if (d == ResumeRule::SwitchOn) {
                resumesDone++;
                sinkStart();
            }
        }
        if (!panelDeciding) {
            (void)ResumeRule::expire(nv, rtcRuns, rtc());
        }
    }
    void queue(uint8_t type, const std::vector<uint32_t> &o, std::function<void(bool)> done = nullptr, bool ext = false, uint8_t id = 255)
    {
        Frame f = {};
        const uint16_t h = (uint16_t)((ext ? 0x8000u : 0u) | (o.size() << 12) | ((id != 255 ? id : srcId) << 9) | 0x100u | (srcRev << 6) |
                                      (srcRev == kRev3 ? 0u : 0u) | 0x20u | type);
        f.b[0] = (uint8_t)h, f.b[1] = (uint8_t)(h >> 8);
        for (size_t i = 0; i < o.size(); i++) {
            memcpy(&f.b[2 + 4 * i], &o[i], 4);
        }
        f.len = (uint16_t)(2 + 4 * o.size());
        srcQ.push_back(f);
        if (done) {
            srcDone = done;
        }
    }
    void ctrl(uint8_t t) { queue(t, {}); }
    void sendCaps()
    {
        if (p.sameId) {
            srcId = 0;
        }
        c = C::Caps;
        srcRev = srcRev > p.rev ? p.rev : srcRev;
        queue(D_SRC_CAP, offers, [this](bool good) {
            if (good) {
                c     = C::WaitReq;
                reqBy = now + p.senderMs * 1000u;
                capsLeft = p.nCaps;
            } else if (explicitC) {
                softOut();
            } else if (capsLeft == 0) {
                c = C::Dead;
            } else {
                capsAt = now + p.capsMs * 1000u;
                c      = C::Caps;
            }
        });
    }
    void softOut()
    {
        srcReset();
        softs++;
        ctrl(C_SOFT_RESET);
        srcDone = [this](bool good) { if (!good) hardReset(true); };
        c     = C::SoftWait;
        reqBy = now + 30000u;
        if (p.idAfterSoft == false) {
            srcId = 0;
        }
    }
    void changeOffers(const std::vector<uint32_t> &o)
    {
        offers = o;
        if (c == C::Ready || c == C::WaitNew) {
            sendCaps();
        }
    }
    void srcTask()
    {
        if (!plugged) {
            return;
        }
        if (cutAt != 0 && now >= cutAt) {
            cut();
            return;
        }
        if (cutAt != 0) {
            return;
        }
        if (!vbus) {
            if (now >= vbusOnAt) {
                vbus     = true;
                if (!barrel) {
                    panelPowerOn();
                }
                mv       = 5000;
                ma       = 3000;
                srcRev   = p.rev;
                capsLeft = p.nCaps;
                capsAt   = now + p.firstMs * 1000u;
                c        = p.mute ? C::Dead : C::Caps;
                srcReset();
            }
            return;
        }
        if (srcGcDue && now >= srcGcAt) {
            srcGcDue = false;
            send(false, srcGc, 2, false);
            return;
        }
        if (c == C::Caps && !srcBusy && srcQ.empty() && now >= capsAt && capsLeft != 0) {
            capsLeft--;
            sendCaps();
        }
        if (c == C::Caps && capsLeft == 0 && !srcBusy && srcQ.empty() && now >= capsAt) {
            c = C::Dead;
        }
        if (c == C::WaitReq && now >= reqBy) {
            hardReset(true);
            return;
        }
        if (c == C::SoftWait && now >= reqBy) {
            hardReset(true);
            return;
        }
        if (c == C::Accept && now >= nextAt) {
            queue(C_ACCEPT, {}, [this](bool good) { if (!good) softOut(); });
            c      = C::Supply;
            nextAt = now + p.psMs * 1000u;
        }
        if (c == C::Supply && !(newPps && p.ppsHangs) && now >= nextAt && !srcBusy && srcQ.empty()) {
            mv = newMv, ma = newMa, isPps = newPps;
            c  = C::Ready;
            explicitC = true;
            queue(C_PS_RDY, {}, [this](bool good) { if (!good) hardReset(true); });
        }
        if (isPps && explicitC && now >= ppsBy) {
            expired++;
            hardReset(true);
            return;
        }
        if (srcBusy && srcEnd != 0 && now - srcEnd > 1000u) {   /* no GoodCRC */
            srcEnd = 0;
            if (++srcTry <= (srcRev == kRev3 ? 2 : 3)) {
                srcTxOn = false;
            } else {
                srcBusy = srcTxOn = false;
                srcQ.pop_front();
                srcId = (uint8_t)((srcId + 1) & 7);
                if (srcDone) {
                    auto d = srcDone;
                    srcDone = nullptr;
                    d(false);
                }
            }
            return;
        }
        if (!srcQ.empty() && air.empty() && !srcTxOn && now - busUs > 60u) {
            if (!srcBusy) {
                srcBusy = true;
                srcTry  = 0;
                srcF    = srcQ.front();
                const uint16_t h = (uint16_t)((srcF.b[0] | (srcF.b[1] << 8)) & ~0x0E00u) | (uint16_t)(srcId << 9);
                srcF.b[1] = (uint8_t)(h >> 8);
            }
            srcTxOn = true;
            srcEnd  = 0;
            send(false, srcF.b, srcF.len, false);
        }
    }
    void srcGoodCrc(uint8_t id)
    {
        if (!srcBusy || id != ((srcF.b[1] >> 1) & 7u)) {
            return;
        }
        srcBusy = false;
        srcTxOn = false;
        srcEnd  = 0;
        srcQ.pop_front();
        srcId = (uint8_t)((srcId + 1) & 7);
        if (srcDone && srcQ.empty()) {
            auto d = srcDone;
            srcDone = nullptr;
            d(true);
        }
    }
    void srcRx(const Frame &f)
    {
        const uint16_t h = (uint16_t)(f.b[0] | (f.b[1] << 8));
        if (hIs(h, C_GOODCRC)) {
            srcGoodCrc(hId(h));
            return;
        }
        if (c == C::Off || p.mute) {
            return;
        }
        if (c == C::Dead && !(p.getCapWhenDead && hIs(h, C_GET_SRC_CAP))) {
            return;
        }
        if ((h & 0x120u) != 0u) {
            err = "the sink's header says source or DFP";
        }
        srcGcDue = true;
        srcGcAt  = now + 40u;
        const uint16_t g = (uint16_t)((h & 0x0E00u) | 0x100u | (kRev2 << 6) | 0x20u | C_GOODCRC);
        srcGc[0] = (uint8_t)g, srcGc[1] = (uint8_t)(g >> 8);
        if (!hIs(h, C_SOFT_RESET) && haveId == hId(h)) {
            return;
        }
        haveId = hId(h);
        if (hRev(h) < srcRev && !hIs(h, C_SOFT_RESET)) {
            srcRev = hRev(h);
        }
        uint32_t o = 0;
        memcpy(&o, &f.b[2], 4);
        if (hIs(h, C_SOFT_RESET)) {
            switch (p.soft) {
            case Profile::SOFT_HARD: hardReset(true); return;
            case Profile::SOFT_MUTE: return;
            default: break;
            }
            const bool gc = srcGcDue;
            srcReset();
            srcGcDue = gc;
            haveId   = 0;
            ctrl(C_ACCEPT);
            srcDone = [this](bool) { if (p.soft == Profile::SOFT_OK) { capsAt = now + 5000u; capsLeft = p.nCaps; c = C::Caps; } else c = C::Ready; };
            return;
        }
        if (hIs(h, C_ACCEPT) && c == C::SoftWait) {
            capsAt   = now + 5000u;
            capsLeft = p.nCaps;
            c        = C::Caps;
            return;
        }
        if (hIs(h, C_GET_SRC_CAP)) {
            if (p.getCap && !srcBusy) {
                capsLeft = p.nCaps;
                sendCaps();
            }
            return;
        }
        if (hIs(h, C_NOT_SUPPORTED) || hIs(h, C_REJECT)) {
            ns++;
            return;
        }
        if (hNdo(h) == 1u && hType(h) == D_REQUEST && !hExt(h)) {
            onRequest(o);
        }
    }
    void onRequest(uint32_t o)
    {
        reqs++;
        ppsBy = now + p.ppsMs * 1000ull;
        if (c == C::WaitNew && p.strict) {
            softOut();
            return;
        }
        if (c == C::Accept || (c == C::Supply && !p.ppsHangs)) {
            return;
        }
        const uint32_t pos = (o >> 28) & 7u;
        if (pos == 0u || pos > offers.size()) {
            err = "a Request for an offer that is not there";
            return;
        }
        const uint32_t q = offers[pos - 1u];
        uint32_t v, a;
        const bool pps = (q >> 28) == 0xCu;
        if (pps) {
            v = ((o >> 9) & 0x7FFu) * 20u;
            a = (o & 0x7Fu) * 50u;
            if (v > ((q >> 17) & 0xFFu) * 100u || v < ((q >> 8) & 0xFFu) * 100u || a > (q & 0x7Fu) * 50u) {
                err = "a PPS Request outside the offer";
            }
        } else {
            v = ((q >> 10) & 0x3FFu) * 50u;
            a = ((o >> 10) & 0x3FFu) * 10u;
            if (a > (q & 0x3FFu) * 10u) {
                err = "a fixed Request over the offer";
            }
        }
        if (v != 5000u && ((v != CFG_PD_MV && v != CFG_PD_LOW_MV) || a != CFG_PD_MA)) {
            err = "a Request for " + std::to_string(v) + " mV " + std::to_string(a) + " mA";
        }
        c = C::Ready;
        if (v != 5000u && waits != 0) {
            waits -= waits > 0 ? 1 : 0;
            ctrl(C_WAIT);
            c = explicitC ? C::Ready : C::WaitNew;
            return;
        }
        if (v != 5000u && rejects != 0) {
            rejects -= rejects > 0 ? 1 : 0;
            ctrl(C_REJECT);
            c = explicitC ? C::Ready : C::WaitNew;
            return;
        }
        if (pps && p.rejectPps != 0) {
            ctrl(C_REJECT);
            c = explicitC ? C::Ready : C::WaitNew;
            return;
        }
        newMv = v, newMa = a, newPps = pps;
        c      = C::Accept;
        nextAt = now + p.acceptMs * 1000u;
    }

    /* our main board starts again, the charger notices nothing */
    void restart()
    {
        link.~PdLink();
        new (&link) PdLink();
        pol.~PdPolicy();
        new (&pol) PdPolicy(link);
        sinkStart();
    }

    /* ---- sink: what UsbPd.cpp does ---- */
    void sinkStart()
    {
        sinkOn = true;
        starts++;
        attachAt = now + 190000u + (barrel ? 120000u : 20000u);   /* start of the main board, then the plug check */
        sinkTx = gcDue = hrIn = hrOut = sinkOurs = sinkHard = false;
        armState = 0;
        link.tail = link.head;
    }
    void sinkTask()
    {
        if (!sinkOn) {
            if (onAt != 0 && now >= onAt && (vbus || barrel) && plugged) {
                onAt = 0;
                sinkStart();
            }
            return;
        }
        if (gcDue && now >= gcAt) {
            gcDue  = false;
            sinkTx = true;
            sinkOurs = false;
            send(true, gcb, 2, false);
        }
        if (now < passAt) {
            return;
        }
        passAt = now + passUs;
        if (stallAt != 0 && now >= stallAt) {
            stallAt = 0;
            passAt  = now + stallUs;
        }
        if (!pol.attached()) {
            if (now >= attachAt && vbus && plugged) {
                pol.attach(ms());
                rp = 0;
            }
            return;
        }
        if ((!vbus && !pol.vbusMayDrop()) || (!plugged && now - outAt > 20000u)) {   /* VBUS gone, or CC low for 20 ms */
            pol.detach(ms());
            attachAt = now + 120000u;
            return;
        }
        if (pol.wantRp() && air.empty() && now - busUs > 2000u) {
            rp = p.ngRp ? PdPolicy::RP_1A5 : PdPolicy::RP_3A0;
            pol.rpRead();
        }
        if (hrIn) {
            hrIn = false;
            if (!barrel) {
                askPanel(ResumeRule::Chargers);
            }
            pol.hardIn(ms());
        }
        if (hrOut) {
            hrOut = false;
            pol.hardSent(ms());
        }
        const PdPolicy::Env e = {barrel, armState, rp, !barrel && mv >= CFG_SUPPLY_LOW_MV};
        if (ms() != lastMs || link.tail != link.head || link.gotGc || link.awaitGc) {
            lastMs = ms();
            pol.step(ms(), (uint32_t)now, e);
            (void)pol.events();
            if (pol.takeArm()) {
                askPanel(ResumeRule::Ours);
            }
            if (pol.takeForget()) {
                askPanel(ResumeRule::Forget);
            }
        }
        const bool hard = pol.wantHard() && !sinkHard && !hrOut;
        if ((link.out == PdLink::Queued || hard) && !sinkTx && !gcDue && air.empty() && now - busUs >= 30u) {
            sinkTx = true;
            if (hard) {
                sinkHard = true;
                send(true, nullptr, 0, true);
            } else {
                sinkOurs = true;
                link.sending();
                send(true, link.buf, link.len, false);
            }
        }
    }

    void deliver(const Frame &f)
    {
        busUs = now;
        if (f.fromSink) {
            sinkTx = false;
            if (f.hard) {
                sinkHard = false;
                hrOut    = true;
                if (vbus && !p.mute) {
                    hardReset(false);
                }
                return;
            }
            if (sinkOurs) {
                sinkOurs = false;
                link.sentEnd((uint32_t)now);
            }
            if (!f.bad && vbus && plugged) {
                srcRx(f);
            }
            return;
        }
        if (!f.hard && !f.cable && srcBusy && srcTxOn && !hIs((uint16_t)(f.b[0] | (f.b[1] << 8)), C_GOODCRC)) {
            srcEnd = now;
        }
        if (!sinkOn || !pol.attached() || !plugged) {
            return;
        }
        if (f.hard) {
            hrIn = true;
            return;
        }
        if (f.bad || f.cable) {
            return;   /* wrong CRC: the PHY does not hand it over */
        }
        if (link.rx(f.b, (uint16_t)(f.len + 4u), (uint32_t)now, ms())) {
            gcb[0] = link.gc[0], gcb[1] = link.gc[1];
            gcDue = true;
            gcAt  = now + 30u;
        }
    }

    void check()
    {
        const bool ok = sinkOn && pol.ok();
        if (ok && !wasOk) {
            okAt = okAt == 0 ? now : okAt;
        }
        if (!ok && wasOk) {
            drops++;
        }
        wasOk = ok;
        if (ok && plugged && ((mv != CFG_PD_MV && mv != CFG_PD_LOW_MV) || mv != pol.mv() || ma < CFG_PD_MA)) {
            badSince = badSince == 0 ? now : badSince;
            if (now - badSince > 3000u && err.empty()) {
                err = "says " + std::to_string(pol.mv()) + " mV, the charger gives " + std::to_string(mv) + " mV " + std::to_string(ma) + " mA";
            }
        } else {
            badSince = 0;
        }
    }

    void run(uint64_t us)
    {
        const uint64_t end = now + us;
        while (now < end) {
            now += 25u;
            for (size_t i = 0; i < air.size();) {
                if (now >= air[i].end) {
                    const Frame f = air[i];
                    air.erase(air.begin() + (ptrdiff_t)i);
                    deliver(f);
                } else {
                    i++;
                }
            }
            srcTask();
            panelTask();
            sinkTask();
            if (p.script) {
                p.script(*this, now);
            }
            check();
        }
    }
};

uint32_t r32(uint32_t i) { i *= 2654435761u; return i ^ (i >> 15); }

int g_fail, g_cases;

void show(const Sim &s)
{
    static const char *const k[] = {"<", ">", "> lost", "plug", "unplug", "< HARD", "> HARD", ""};
    for (uint16_t i = 0; i < s.pol.records(); i++) {
        const PdPolicy::Rec &r = s.pol.record(i);
        printf("      %6u ms %-7s %04x %08x type %u ndo %u id %u tries %u\n", r.ms, k[r.kind], r.hdr, r.obj, hType(r.hdr), hNdo(r.hdr), hId(r.hdr), r.tries);
    }
}

void expect(const Sim &s, const char *what, bool good, const char *detail)
{
    g_cases++;
    if (!good) {
        g_fail++;
        if (g_fail <= 12) {
            printf("  FAIL %s (%s): %s. ok %d why %u state %u, charger %u mV %u mA state %d, cuts %d hard %d\n", s.p.name.c_str(), what, detail, s.pol.ok(),
                   s.pol.why(), (unsigned)s.pol.state(), s.mv, s.ma, (int)s.c, s.cuts, s.hardByCharger);
            show(s);
        }
    }
}

/* script helper: once at a time after the contract or after VBUS */
bool at(uint64_t now, uint64_t us) { return now == us - us % 25u; }

std::vector<Profile> profiles()
{
    const uint32_t f5 = fixedPdo(5000, 3000), f9 = fixedPdo(9000, 3000), f15 = fixedPdo(15000, 3000), f20 = fixedPdo(20000, 3250), f20c = fixedPdo(20000, 3000),
                   f20h = fixedPdo(20000, 5000), p21 = ppsPdo(3300, 21000, 3000), p21h = ppsPdo(3300, 21000, 5000), p11 = ppsPdo(3300, 11000, 3000);
    const std::vector<uint32_t> good = {f5, f9, f15, f20, p21};
    std::vector<Profile> v;
    auto add = [&](const char *n, std::vector<uint32_t> o, std::function<void(Profile &)> f = nullptr) {
        Profile p;
        p.name = n;
        p.pdo  = std::move(o);
        if (f) {
            f(p);
        }
        v.push_back(p);
    };
    auto no = [](uint8_t why) { return [why](Profile &p) { p.ok = false; p.why = why; }; };
    auto at20 = [](Profile &p) { p.mv = 20000; };
    add("PD3 65 W, PPS 21 V 3 A", good);
    add("the bench charger: 5/9/15 V 3 A, 20 V 3.25 A, no PPS", {0x0A01912Cu, 0x0002D12Cu, 0x0004B12Cu, 0x00064145u}, at20);
    add("PD3 100 W, PPS 21 V 5 A", {f5, f9, f15, f20h, p11, p21h});
    add("PD2 65 W, fixed only", {f5, f9, f15, f20}, [&](Profile &p) { p.rev = kRev2; p.mv = 20000; });
    add("PD3 60 W, fixed only", {f5, f9, f15, f20c}, at20);
    add("100 W, fixed 20 V 5 A, no PPS", {f5, f9, f15, f20h}, at20);
    add("20 V 3 A, PPS to 11 V only", {f5, f9, f15, f20, p11}, at20);
    add("45 W, PPS 21 V 2.25 A", {f5, f9, f15, fixedPdo(20000, 2250), ppsPdo(3300, 21000, 2250)}, no(PdPolicy::W_LOW_I));
    add("20 V 2.99 A", {f5, f9, f15, fixedPdo(20000, 2990)}, no(PdPolicy::W_LOW_I));
    add("fixed 21 V 3 A, PD2", {f5, f9, fixedPdo(21000, 3000)}, [](Profile &p) { p.rev = kRev2; });
    add("fixed 21 V 2.5 A", {f5, fixedPdo(21000, 2500)}, no(PdPolicy::W_LOW_I));
    add("fixed 21 V 2.5 A and 20 V 3 A", {f5, f20c, fixedPdo(21000, 2500)}, at20);
    add("fixed 21 V 3 A and PPS", {f5, f20, fixedPdo(21000, 3000), p21});
    add("fixed 21 V 2 A, PPS 21 V 3 A", {f5, fixedPdo(21000, 2000), p21});
    add("27 W: 9 V at most", {f5, f9}, no(PdPolicy::W_NO_21V));
    add("45 W: 15 V 3 A at most", {f5, f9, f15}, no(PdPolicy::W_NO_21V));
    add("5 V only", {f5}, no(PdPolicy::W_NO_21V));
    add("5 V 0.5 A only", {fixedPdo(5000, 500)}, no(PdPolicy::W_NO_21V));
    add("odd voltages, 19 and 20.5 V", {f5, fixedPdo(19000, 3500), fixedPdo(20500, 3000)}, no(PdPolicy::W_NO_21V));
    add("empty offers behind", {f5, f20, p21, 0u, 0u});
    add("EPR charger, AVS offers", {f5, f9, f15, f20h | (1u << 23), p21h, 0xD0000000u | (280u << 17) | (150u << 8) | 140u});
    add("AVS over 21 V, no 20 V", {f5, f15, 0xD0000000u | (280u << 17) | (150u << 8) | 140u, 0xE0000000u | (325u << 10) | 325u}, no(PdPolicy::W_NO_21V));
    add("30 W, PPS 5-16 V 2 A", {f5, f9, f15, ppsPdo(5000, 11000, 3000), ppsPdo(5000, 16000, 2000)}, no(PdPolicy::W_NO_21V));
    add("power limited, 45 W", {f5, f9, f15, fixedPdo(20000, 2250), ppsPdo(3300, 21000, 3000, true)}, no(PdPolicy::W_PPS_POWER));
    add("power limited, 65 W", {f5, f9, f15, f20, ppsPdo(3300, 21000, 3000, true)});
    add("power limited, 60 W or a 3 A cable: 20 V it is", {f5, f9, f15, f20c, ppsPdo(3300, 21000, 3000, true)}, at20);
    add("PPS rejected, 20 V works", good, [](Profile &p) { p.rejectPps = 1; p.mv = 20000; });
    add("PPS accepted, never ready, 20 V works", good, [](Profile &p) { p.ppsHangs = true; p.mv = 20000; p.ms = 9000; });
    add("Wait 3 times, then Accept", good, [](Profile &p) { p.waits = 3; });
    add("Wait 25 times, then Accept", good, [](Profile &p) { p.waits = 25; p.ms = 12000; });
    add("Wait for ever", good, [](Profile &p) { p.waits = -1; p.ok = false; p.why = PdPolicy::W_WAIT; p.ms = 10000; });
    add("Reject once: 20 V then", good, [](Profile &p) { p.rejects = 1; p.mv = 20000; });
    add("Reject twice: 5 V, then 21 V", good, [](Profile &p) { p.rejects = 2; });
    add("Reject for ever", good, [](Profile &p) { p.rejects = -1; p.ok = false; p.why = PdPolicy::W_REJECT; });
    add("Reject for ever, starts over each time", good, [](Profile &p) { p.rejects = -1; p.strict = true; p.ok = false; p.why = PdPolicy::W_REJECT; p.ms = 8000; });
    add("slow: Accept 24 ms, PS_RDY 550 ms", good, [](Profile &p) { p.acceptMs = 24; p.psMs = 550; });
    add("very slow: Accept 60 ms, PS_RDY 650 ms", good, [](Profile &p) { p.acceptMs = 60; p.psMs = 650; });
    add("fast: Accept and PS_RDY at once", good, [](Profile &p) { p.acceptMs = 0; p.psMs = 0; });
    add("short patience: 24 ms", good, [](Profile &p) { p.senderMs = 24; });
    add("MessageID 0 for every offer", good, [](Profile &p) { p.sameId = true; });
    add("offers every 100 ms", good, [](Profile &p) { p.capsMs = 100; });
    add("offers every 1 s", good, [](Profile &p) { p.capsMs = 1000; });
    add("never SinkTxOk", good, [](Profile &p) { p.ngRp = true; p.ms = 30000; });
    add("no Get_Source_Cap", good, [](Profile &p) { p.getCap = false; });
    add("Soft_Reset makes it cut VBUS", good, [](Profile &p) { p.soft = Profile::SOFT_HARD; });
    add("Soft_Reset accepted, no offers after it", good, [](Profile &p) { p.soft = Profile::SOFT_NO_CAPS; });
    add("Soft_Reset ignored", good, [](Profile &p) { p.soft = Profile::SOFT_MUTE; });
    add("no PD at all", {f5}, [](Profile &p) { p.mute = true; p.ok = false; p.why = PdPolicy::W_NO_PD; p.ms = 25000; });
    /* what it does in the middle */
    add("offers go from 21 V to 20 V and back", good, [f5, f20, good](Profile &p) {
        p.ms = 9000;
        p.script = [f5, f20, good](Sim &s, uint64_t t) {
            if (at(t, 3000000)) s.changeOffers({f5, f20});
            if (at(t, 5000000)) { if (s.sinkOn && s.pol.spoken() && s.pol.mv() != 20000u) s.err = "not at 20 V in between"; s.changeOffers(good); }
        };
    });
    add("offers drop to 9 V, come back", good, [f5, f9, good](Profile &p) {
        p.ms = 9000;
        p.script = [f5, f9, good](Sim &s, uint64_t t) {
            if (at(t, 3000000)) s.changeOffers({f5, f9});
            if (at(t, 5000000)) { if (s.pol.ok()) s.err = "contract kept without the offer"; s.changeOffers(good); }
        };
    });
    add("offers go for good", good, [f5, f9](Profile &p) {
        p.ok = false; p.why = PdPolicy::W_NO_21V;
        p.script = [f5, f9](Sim &s, uint64_t t) { if (at(t, 3000000)) s.changeOffers({f5, f9}); };
    });
    add("21 V comes later", {f5, f9}, [good](Profile &p) { p.script = [good](Sim &s, uint64_t t) { if (at(t, 3000000)) s.changeOffers(good); }; });
    add("same offers again and again", good, [](Profile &p) {
        p.ms = 9000;
        p.script = [](Sim &s, uint64_t t) {
            if (t > 2000000 && t % 700000 == 0 && s.c == Sim::C::Ready) s.sendCaps();
            if (s.drops != 0) s.err = "the contract flickers";
        };
    });
    add("offers in another order", good, [good](Profile &p) {
        p.script = [good](Sim &s, uint64_t t) { if (at(t, 3000000)) s.changeOffers({good[0], good[4]}); if (s.drops != 0) s.err = "the contract flickers"; };
    });
    add("Soft_Reset from the charger", good, [](Profile &p) {
        p.script = [](Sim &s, uint64_t t) { if (at(t, 3500000) && s.c == Sim::C::Ready) s.softOut(); if (s.drops != 0) s.err = "the contract flickers"; };
    });
    add("Soft_Reset, ids from 0 again", good, [](Profile &p) { p.idAfterSoft = false; p.script = [](Sim &s, uint64_t t) { if (at(t, 3500000) && s.c == Sim::C::Ready) s.softOut(); }; });
    add("Hard Reset from the charger", good, [](Profile &p) { p.cutsMax = 1; p.needCut = true; p.ms = 8000; p.script = [](Sim &s, uint64_t) { if (s.hardByCharger == 0 && s.sinkOn && s.pol.ok()) s.hardReset(true); }; });
    add("Hard Reset in the middle of it", good, [](Profile &p) { p.cutsMax = 1; p.needCut = true; p.ms = 8000; p.script = [](Sim &s, uint64_t t) { if (s.reqs == 1 && s.hardByCharger == 0 && s.c == Sim::C::Supply) s.hardReset(true); (void)t; }; });
    auto storm = [](uint8_t type, std::vector<uint32_t> o, bool ext, uint32_t every) {
        return [=](Profile &p) {
            p.ms = 9000;
            p.script = [=](Sim &s, uint64_t t) {
                if (t % (every * 1000ull) == 0 && s.c == Sim::C::Ready && s.srcQ.empty() && !s.srcBusy) s.queue(type, o, nullptr, ext);
                if (s.drops != 0) s.err = "the contract flickers";
            };
        };
    };
    add("VDM storm, every 10 ms", good, storm(D_VDM, {0xFF008001u}, false, 10));
    add("VDM storm, PD2", {f5, fixedPdo(21000, 3000)}, [storm](Profile &p) { storm(D_VDM, {0xFF008001u}, false, 5)(p); p.rev = kRev2; });
    add("VDM answers nobody asked for", good, storm(D_VDM, {0xFF008041u, 1u, 2u}, false, 20));
    add("vendor messages", good, storm(D_VDM, {0x04E80010u, 5u}, false, 20));
    add("Alert", good, storm(6, {0x02000000u}, false, 200));
    add("Get_Status", good, storm(0x12, {}, false, 100));
    add("Get_Sink_Cap", good, storm(C_GET_SNK_CAP, {}, false, 100));
    add("DR_Swap", good, storm(9, {}, false, 100));
    add("PR_Swap", good, storm(10, {}, false, 100));
    add("VCONN_Swap", good, storm(11, {}, false, 100));
    add("Ping", good, storm(C_PING, {}, false, 50));
    add("BIST test data", good, storm(D_BIST, {0x80000000u, 0, 0, 0, 0, 0, 0}, false, 100));
    add("unknown control message", good, storm(0x1E, {}, false, 100));
    add("extended, one part", good, storm(2, {0x8004u, 0u}, true, 100));
    add("extended, first of many parts", good, storm(6, {0x8000u | 100u, 0u, 0u, 0u, 0u, 0u, 0u}, true, 300));
    add("extended, unchunked", good, storm(2, {8u, 0u, 0u}, true, 100));
    add("Accept and PS_RDY out of turn", good, storm(C_ACCEPT, {}, false, 150));
    add("Alert right after the offer", good, [](Profile &p) {
        p.acceptMs = 10;
        p.script = [](Sim &s, uint64_t) { static uint64_t done; if (s.reqs == 1 && s.c == Sim::C::Accept && done != s.nextAt) { done = s.nextAt; s.queue(6, {0x02000000u}); } };
    });
    add("Get_Sink_Cap before the offer", good, [](Profile &p) { p.firstMs = 700; p.script = [](Sim &s, uint64_t t) { if (at(t, 500000) && s.vbus) s.queue(C_GET_SNK_CAP, {}); }; });
    add("cable traffic on the line", good, [](Profile &p) { p.script = [](Sim &s, uint64_t t) { if (t % 50000 == 0 && s.air.empty()) s.send(false, nullptr, 0, false, true); }; });
    for (uint32_t k : {1u, 2u, 5u, 20u, 50u}) {
        add(("offers " + std::to_string(k) + " times, then silent").c_str(), good, [k](Profile &p) { p.nCaps = k; p.ms = 15000; });
    }
    add("offers once, answers when asked", good, [](Profile &p) { p.nCaps = 1; p.getCapWhenDead = true; p.ms = 8000; });
    return v;
}

/* The charger has given up before we listen: 1 yes, 0 no, -1 too close to say (each offer takes up to 10 ms of tries more) */
int isLate(const Profile &p, uint64_t startUs)
{
    const uint64_t from = startUs + 210000u, last = 1000u + (p.firstMs + (uint64_t)p.capsMs * (p.nCaps - 1u)) * 1000u;
    return p.mute || from > last + p.nCaps * 10000u ? 1 : from < last ? 0 : -1;
}

/* One run: expectation checked */
void one(const Profile &p, uint32_t seed, bool barrel, uint64_t startUs, uint32_t passUs, const char *what)
{
    Sim s(p, seed, barrel);
    s.passUs = passUs;
    s.onAt   = barrel ? 25u : startUs;
    s.run(p.ms * 1000ull + (barrel ? 0u : startUs) + 4000000u);
    char d[160] = "";
    bool good = s.err.empty();
    if (!good) {
        snprintf(d, sizeof(d), "%s", s.err.c_str());
    }
    const int  l    = isLate(p, startUs);
    const bool late = !barrel && (l == 1 || (l < 0 && !s.pol.spoken()));
    /* Without the 24 V input: a charger that is silent when we start is reset once, and both boards come back. A charger's own Hard
     * Reset: the same. Offers over before the main board is up again: no second reset, on, on 5 V. */
    const bool deaf = p.mute || p.nCaps < 5u;
    if (good && late && p.getCapWhenDead) {
        good = s.pol.ok() && s.cuts == 0 && s.pol.mv() == p.mv;
        snprintf(d, sizeof(d), "it answers Get_Source_Cap: no cut");
    } else if (good && late && deaf) {
        good = !s.pol.ok() && s.sinkOn && s.cuts == (p.mute ? 0 : 1) && s.pol.why() == PdPolicy::W_NO_PD && s.resumesDone == s.cuts;
        snprintf(d, sizeof(d), "silent: on, on 5 V, resets %d, back %d", s.cuts, s.resumesDone);
    } else if (good && !barrel && (late || p.needCut)) {
        const int want = (late ? 1 : 0) + (p.needCut && s.hardByCharger != 0 ? 1 : 0);
        good = s.sinkOn && s.cuts == want && s.resumesDone == want && s.pol.ok() == p.ok && (p.ok ? s.pol.mv() == p.mv : s.pol.why() == p.why);
        snprintf(d, sizeof(d), "cut %d times, %d expected, back %d", s.cuts, want, s.resumesDone);
    } else if (good) {
        good = s.pol.ok() == p.ok && (p.ok ? s.pol.mv() == p.mv && s.pol.ma() == CFG_PD_MA && s.mv == p.mv : s.pol.why() == p.why) && s.cuts <= p.cutsMax && (barrel || s.sinkOn) &&
               s.pol.n.hardOut <= (p.mute || p.nCaps == 1u ? 2u : p.needCut || p.ppsHangs ? 1u : 0u);
        snprintf(d, sizeof(d), "expected ok %d %u mV why %u, hard out %u", p.ok, p.mv, p.why, s.pol.n.hardOut);
    }
    if (good && p.ok && !late && !p.mute && s.expired != 0) {
        good = false;
        snprintf(d, sizeof(d), "PPS ran out");
    }
    expect(s, what, good, d);
}

}  // namespace

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    const uint32_t runs = argc > 1 ? (uint32_t)atoi(argv[1]) : 1500u;
    const std::vector<Profile> all = profiles();
    int f0 = 0;
    auto line = [&](const char *t) { printf("%-64s %s\n", t, g_fail == f0 ? "PASS" : "FAIL"); f0 = g_fail; };

    for (const Profile &p : all) {
        one(p, 7u, false, 300000u, 200u, "USB, start 0.3 s");
        one(p, 7u, false, 2900000u, 200u, "USB, start 2.9 s");
        one(p, 7u, false, 40000000u, 200u, "USB, start 40 s");
        one(p, 9u, true, 0u, 200u, "24 V in");
        one(p, 9u, false, 700000u, 1000u, "USB, loop 1 ms");
    }
    printf("%u profiles, %d runs\n", (unsigned)all.size(), g_cases);
    line("every charger: contract or the right reason, no cut by us");

    {   /* attach at any moment of the traffic */
        for (uint32_t i = 0; i < 1200u; i++) {
            one(all[0], i + 1u, false, 200000u + i * 311u, 200u, "start at any moment");
        }
        line("start at 1200 moments of the traffic");
    }
    {   /* detach at any moment, plug in again */
        for (uint32_t i = 0; i < 1500u; i++) {
            const Profile &p = all[i % all.size()];
            Sim s(p, i + 3u, true);
            s.onAt = 25u;
            s.run(200000u + i * 2111u);
            s.plugged = false;
            s.outAt = s.now;
            s.vbus = false;
            s.cutAt = 0;
            s.mv = s.ma = 0;
            s.air.clear();
            s.sinkTx = s.gcDue = s.sinkOurs = s.sinkHard = false;
            s.run(25000u);
            const bool stillOk = s.pol.ok();
            s.run(3100000u);
            expect(s, "detach", !stillOk && !s.pol.ok() && !s.pol.attached(), "unplugged: no contract, state back at the start");
            s.plugged = true;
            s.vbusOn(1000);
            s.waits = p.waits, s.rejects = p.rejects, s.offers = p.pdo;
            if (!p.script) {
                s.run((uint64_t)p.ms * 1000u);
                expect(s, "plug in again", s.err.empty() && s.pol.ok() == p.ok, "the same result as at first");
            }
        }
        line("unplugged at any moment, plugged in again");
    }
    {   /* the main loop held up */
        int cut = 0, held = 0;
        for (uint32_t i = 0; i < 1500u; i++) {
            Sim s(all[0], i + 11u, false);
            s.onAt    = 300000u;
            s.stallAt = 510000u + i * 400u;
            s.stallUs = 60000u;
            s.run(4000000u);
            cut += s.cuts;
            held += s.link.nHeld != 0u;
            expect(s, "loop held 60 ms", s.err.empty() && (s.pol.ok() || s.cuts != 0), "contract in the end");
        }
        printf("  main loop held 60 ms somewhere in 0.6 s: %d of 1500 cut, GoodCRC held back in %d\n", cut, held);
        line("main loop held up");
    }
    {   /* PPS for an hour, 5 % of all messages lost */
        const double losses[] = {0.0, 0.05, 0.2};
        for (double L : losses) {
            for (int ng = 0; ng < 2; ng++) {
                Profile p = all[0];
                p.name    = "PPS for an hour";
                p.ngRp    = ng != 0;
                Sim s(p, 77u, false);
                s.onAt      = 300000u;
                s.run(3000000u);
                s.loss      = L;
                s.lossUntil = ~0ull;
                for (int k = 0; k < 36000; k++) {
                    s.run(100000u);
                    if (!s.sinkOn && s.onAt == 0) {
                        s.onAt = s.vbusOnAt + 300000u;
                    }
                }
                char d[120];
                snprintf(d, sizeof(d), "loss %.0f %%, refresh %u, failed %u, expired %d", L * 100.0, s.pol.n.refresh, s.pol.n.refreshFail, s.expired);
                expect(s, "an hour", s.err.empty() && s.expired == 0 && s.pol.n.refresh > 500u && (L > 0.1 || (s.pol.ok() && s.cuts == 0 && s.drops == 0)), d);
                printf("  one hour, %s, cuts %d, contract lost %d times\n", d, s.cuts, s.drops);
            }
        }
        line("PPS kept up for an hour");
    }
    {   /* random loss, then a quiet line: it always ends right */
        const double losses[] = {0.02, 0.05, 0.10, 0.20, 0.40};
        for (double L : losses) {
            int cut = 0, n = 0, first = 0;
            for (uint32_t i = 0; i < runs / 5u; i++) {
                Rng q{i * 2654435761u + 12345u};
                for (int k = 0; k < 5; k++) q.next();
                const Profile &p = all[q.next() % all.size()];
                if (p.script || p.mute || p.nCaps < 50u || p.soft != Profile::SOFT_OK) {
                    continue;
                }
                const bool barrel = (q.next() & 1u) != 0u;
                Sim s(p, q.next(), barrel);
                s.passUs    = q.in(50u, 1500u);
                s.loss      = L;
                s.lossUntil = 6000000u;
                s.onAt      = barrel ? 25u : q.in(100000u, 2500000u);
                for (int k = 0; k < 60; k++) {
                    s.run(100000u);
                    if (!s.sinkOn && s.onAt == 0 && s.cuts != 0) {
                        s.onAt = s.vbusOnAt + 300000u;   /* the owner presses the key again */
                    }
                }
                first += s.pol.ok();
                s.run(p.ms * 1000ull + 6000000u);
                if (!s.sinkOn) {
                    s.onAt = s.now + 300000u;
                    s.vbusOn(1000);
                    s.run(p.ms * 1000ull);
                }
                n++;
                cut += !barrel && s.cuts != 0;
                char d[120];
                snprintf(d, sizeof(d), "loss %.0f %%, %s, pass %u us, expected ok %d why %u", L * 100.0, barrel ? "24 V" : "USB", s.passUs, p.ok, p.why);
                const bool good = s.err.empty() && s.pol.ok() == p.ok && (!p.ok || s.pol.mv() == p.mv || s.pol.mv() == 20000u || p.mv == 20000u) && s.pol.state() != PdPolicy::St::Off;
                expect(s, "random loss", good, s.err.empty() ? d : s.err.c_str());
            }
            printf("  %.0f %% lost: %d runs, power cut by the charger in %d\n", L * 100.0, n, cut);
        }
        line("random loss, then the right end");
    }
    {   /* our restart under a contract */
        int cut = 0, n = 0, mid = 0, midCut = 0;
        for (const Profile &p : all) {
            if (p.script || p.mute || !p.ok || p.nCaps < 50u) {
                continue;
            }
            for (uint32_t i = 0; i < 40u; i++) {
                Sim s(p, i + 21u, false);
                s.onAt = 300000u;
                s.run(4000000u + p.ms * 500u + i * 131000u);
                if (!s.pol.ok()) {
                    continue;
                }
                const uint32_t was = s.mv;
                bool busy = false;   /* in the middle of a PPS renewal: PS_RDY finds nobody, and by the spec the charger cuts VBUS */
                for (int k = 0; k < 2; k++) {
                    if (s.cuts != 0) {
                        break;
                    }
                    busy = busy || s.c != Sim::C::Ready || s.srcBusy || s.pol.state() != PdPolicy::St::Ready;
                    s.restart();
                    s.run(p.ms * 1000ull);
                }
                if (busy) {
                    mid++;
                    midCut += s.cuts != 0;
                    continue;
                }
                n++;
                cut += s.cuts != 0;
                const bool may = p.soft == Profile::SOFT_HARD;   /* this kind cuts VBUS on every Soft_Reset, and there is no other way in */
                expect(s, "restart under a contract", s.err.empty() && (may ? s.cuts <= 1 : s.cuts == 0 && s.pol.ok() && (s.mv == was || s.mv == CFG_PD_MV) && s.pol.n.restarts == 1u), "the same contract, VBUS never away");
            }
        }
        printf("  %d restarts under a contract, twice each, VBUS cut in %d (by the charger that answers Soft_Reset that way); %d more in the middle of a renewal, cut in %d\n", n, cut, mid, midCut);
        line("our restart under a contract");
    }
    {   /* silent chargers and the panel's mark */
        int once = 0;
        for (uint32_t i = 0; i < 600u; i++) {   /* any moment, any second of the clock, power that bounces */
            Sim s(all[i % 3u], i + 5u, false);
            s.onAt    = 20000000u + i * 13777u;
            s.rtcFrac = i * 7919u % 1000000u;
            s.run(s.onAt + 2500000u);
            s.bounceAt = i % 4u == 0u ? s.now + r32(i) % 900000u : 0u;
            s.run(9000000u);
            once += s.cuts == 1;
            expect(s, "silent charger", s.err.empty() && s.pol.ok() && s.cuts == 1 && s.resumesDone == 1, "one reset, both boards back, contract");
        }
        printf("  silent chargers: %d of 600 reset once and back\n", once);
        for (int k = 0; k < 3; k++) {   /* an old panel, one that does not answer, a clock that stands still */
            Sim s(all[0], 9u, false);
            s.panelNew     = k != 0;
            s.panelAnswers = k != 1;
            s.rtcRuns      = k != 2;
            s.onAt         = 30000000u;
            s.run(60000000u);
            expect(s, k == 0 ? "old panel" : k == 1 ? "no answer" : "clock stands still", s.sinkOn && s.cuts == 0 && s.pol.n.hardOut == 0u && s.pol.n.armNo == 1u && !s.pol.ok(),
                   "no promise, no Hard Reset, on, on 5 V");
        }
        line("silent charger: reset once, only with the panel's promise");
    }
    {   /* no endless loop */
        Profile p = all[0];
        p.name  = "silent for ever";
        p.nCaps = 0u;
        Sim s(p, 3u, false);
        s.onAt = 1000000u;
        s.run(600000000u);
        expect(s, "ten minutes", s.sinkOn && s.cuts == 1 && s.resumesDone == 1 && s.refusedArms == 1, "one reset, one refusal, still on");
        printf("  a charger that never offers, ten minutes: %d cut, %d back, %d refused, on %d\n", s.cuts, s.resumesDone, s.refusedArms, s.sinkOn);
        Profile q = all[0];
        q.name   = "resets itself again and again";
        q.script = [](Sim &x, uint64_t t) { if (t > 3000000u && t % 5000000u == 0u && x.vbus && x.cutAt == 0) x.hardReset(true); };
        Sim t(q, 3u, false);
        t.onAt = 300000u;
        t.run(120000000u);
        expect(t, "charger in a loop", t.resumesDone == (int)ResumeRule::kMax && !t.sinkOn, "back three times, then off");
        printf("  a charger that resets itself every 5 s: back %d times, then off\n", t.resumesDone);
        for (const Profile &x : all) {   /* a charger that speaks, but has nothing for us */
            if (x.ok || x.mute || x.script) {
                continue;
            }
            Sim u(x, 3u, false);
            u.onAt = 300000u;
            u.run(90000000u);
            expect(u, "speaks, refuses", u.sinkOn && u.cuts == 0 && u.pol.n.hardOut == 0u, "never a Hard Reset");
        }
        line("no loop, and never a Hard Reset to a charger that speaks");
    }
    {   /* any other cut: off stays off */
        int bad = 0;
        for (uint32_t i = 0; i < 400u; i++) {
            Sim s(all[i % all.size()], i + 1u, false);
            if (s.p.script) {
                continue;
            }
            s.onAt = 300000u;
            s.run(2500000u + i * 9973u);
            const int before = s.resumesDone;
            if (s.cutAt != 0 || ResumeRule::marked(s.nv)) {
                continue;   /* a cut by PD is under way */
            }
            s.cut();        /* the mains, or the plug */
            s.run(20000000u);
            bad += s.sinkOn || s.resumesDone != before;
            expect(s, "mains cut", !s.sinkOn && s.resumesDone == before, "off stays off");
        }
        line("any other power cut leaves it off");
        (void)bad;
    }
    printf("%s: %d checks, %d failed\n", g_fail == 0 ? "ALL PASS" : "FAIL", g_cases, g_fail);
    return g_fail == 0 ? 0 : 1;
}
