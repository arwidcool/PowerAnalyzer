/*
 * net/Hislip.cpp - see Hislip.h. Message numbers and rules: IVI-6.1 HiSLIP 1.0.
 */
#include "net/Hislip.h"

#include <string.h>

#include "board_config.h"
#include "net/Services.h"
#include "pa_cold.h"

namespace {

enum Msg : uint8_t {
    mInitialize, mInitializeResponse, mFatalError, mError, mAsyncLock, mAsyncLockResponse, mData, mDataEnd,
    mDeviceClearComplete, mDeviceClearAcknowledge, mAsyncRemoteLocalControl, mAsyncRemoteLocalResponse, mTrigger,
    mInterrupted, mAsyncInterrupted, mAsyncMaximumMessageSize, mAsyncMaximumMessageSizeResponse, mAsyncInitialize,
    mAsyncInitializeResponse, mAsyncDeviceClear, mAsyncServiceRequest, mAsyncStatusQuery, mAsyncStatusResponse,
    mAsyncDeviceClearAcknowledge, mAsyncLockInfo, mAsyncLockInfoResponse,
};
constexpr uint32_t kHdr     = 16u;
constexpr uint8_t  kSlots   = Hislip::kSessions * 2u;
constexpr uint8_t  kNone    = 0xFFu;
static_assert(CFG_ETH_TCP_BUF >= kHdr + CFG_SCPI_OUT + 4u * kHdr, "an answer always fits the send ring");

struct Chan {            /* one TCP connection */
    uint32_t conn;
    uint8_t  ses;        /* kNone until initialised */
    bool     async;
    uint8_t  hdr[kHdr];
    uint8_t  hdrN;
    uint32_t left;       /* payload bytes still to come */
    bool     skip;       /* throw this payload away */
    uint8_t  pay[33];    /* small payloads: sub-address, lock string, 8-byte size */
    uint8_t  payN;
};

struct Sess {
    bool          used, asyncOk;
    uint8_t       sync, async;   /* channel numbers */
    uint16_t      id;
    bool          clearing;      /* device clear: data thrown away until DeviceClearComplete */
    uint32_t      msgId;         /* of the last data message */
    bool          sent;          /* an answer went out and the client has not said it read it */
    bool          excl, shared;
    char          key[33];       /* shared lock string */
    bool          lockWait;
    uint32_t      lockAt;
    char          lockKey[33];
    uint8_t       stbWas;
    Scpi::Session scpi;
};

Net::Slot s_first;
Chan      s_c[kSlots];
Sess      s_s[Hislip::kSessions];
uint16_t  s_nextId = 1u;
uint32_t (*s_ms)();

inline uint32_t g32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
inline void p32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}
inline Net::Slot slot(uint8_t ch) { return (Net::Slot)(s_first + ch); }

PA_COLD bool send(uint8_t ch, uint8_t type, uint8_t ctl, uint32_t param, const void *d = nullptr, uint32_t n = 0u)
{
    if (Net::space(slot(ch)) < kHdr + n) {
        return false;
    }
    uint8_t h[kHdr] = {'H', 'S', type, ctl};
    p32(h + 4, param);
    p32(h + 12, n);
    (void)Net::write(slot(ch), h, kHdr);
    if (n) {
        (void)Net::write(slot(ch), d, n);
    }
    return true;
}

PA_COLD void chanReset(uint8_t ch)
{
    const uint32_t conn = s_c[ch].conn;
    s_c[ch]      = Chan{};
    s_c[ch].conn = conn;
    s_c[ch].ses  = kNone;
}

PA_COLD void sessEnd(Sess &s)
{
    if (!s.used) {
        return;
    }
    Net::close(slot(s.sync));
    chanReset(s.sync);
    if (s.asyncOk) {
        Net::close(slot(s.async));
        chanReset(s.async);
    }
    s.used = s.excl = s.shared = s.lockWait = false;
    Scpi::clear(s.scpi);
}

PA_COLD void fatal(uint8_t ch, uint8_t code)
{
    (void)send(ch, mFatalError, code, 0u);
    if (s_c[ch].ses != kNone) {
        sessEnd(s_s[s_c[ch].ses]);
    } else {
        Net::close(slot(ch));
        chanReset(ch);
    }
}

/* ---------------------------------------------------------------- locks */

/* May s run commands now? Exclusive: only its holder. Shared: only the holders. */
PA_COLD bool mayRun(const Sess &s)
{
    bool anyShared = false;
    for (const Sess &o : s_s) {
        if (o.used && &o != &s && o.excl) {
            return false;
        }
        anyShared = anyShared || (o.used && o.shared);
    }
    return s.excl || s.shared || !anyShared;
}

PA_COLD bool lockTry(Sess &s)
{
    for (const Sess &o : s_s) {
        if (!o.used || &o == &s) {
            continue;
        }
        if (o.excl || (o.shared && !(s.lockKey[0] ? strcmp(o.key, s.lockKey) == 0
                                                  : s.shared && strcmp(o.key, s.key) == 0))) {
            return false;
        }
    }
    if (s.lockKey[0]) {
        s.shared = true;
        memcpy(s.key, s.lockKey, sizeof(s.key));
    } else {
        s.excl = true;
    }
    return true;
}

PA_COLD void lockMsg(Sess &s, const Chan &c, uint8_t ctl, uint32_t param)
{
    if (ctl == 0u) {   /* release: exclusive first */
        const uint8_t r = s.excl ? 1u : s.shared ? 2u : 3u;
        if (s.excl) {
            s.excl = false;
        } else {
            s.shared = false;
        }
        (void)send(s.async, mAsyncLockResponse, r, 0u);
        return;
    }
    memcpy(s.lockKey, c.pay, c.payN);
    s.lockKey[c.payN] = '\0';
    if (s.lockWait || (s.lockKey[0] ? s.shared || s.excl : s.excl)) {
        (void)send(s.async, mAsyncLockResponse, 3u, 0u);   /* already has it */
    } else if (lockTry(s)) {
        (void)send(s.async, mAsyncLockResponse, 1u, 0u);
    } else if (param == 0u) {
        (void)send(s.async, mAsyncLockResponse, 0u, 0u);
    } else {
        s.lockWait = true;
        s.lockAt   = s_ms() + (param > 0x7FFFFFFFu ? 0x7FFFFFFFu : param);
    }
}

/* ---------------------------------------------------------------- messages */

PA_COLD void initialize(uint8_t ch)
{
    for (uint8_t i = 0; i < Hislip::kSessions; i++) {
        Sess &s = s_s[i];
        if (s.used) {
            continue;
        }
        memset((void *)&s, 0, sizeof(s));
        s.used = true;
        s.sync = ch;
        s.id   = s_nextId++;
        Scpi::reset(s.scpi);
        s_c[ch].ses = i;
        (void)send(ch, mInitializeResponse, 0u, (0x0100u << 16) | s.id);
        return;
    }
    fatal(ch, 4u);
}

PA_COLD void asyncInitialize(uint8_t ch, uint16_t id)
{
    for (uint8_t i = 0; i < Hislip::kSessions; i++) {
        Sess &s = s_s[i];
        if (s.used && !s.asyncOk && s.id == id) {
            s.async        = ch;
            s.asyncOk      = true;
            s_c[ch].ses   = i;
            s_c[ch].async = true;
            (void)send(ch, mAsyncInitializeResponse, 0u, CFG_HISLIP_VENDOR);
            return;
        }
    }
    fatal(ch, 3u);
}

/* The header of a data message or trigger: bookkeeping before its payload. */
PA_COLD void dataHeader(Sess &s, uint8_t ctl, uint32_t id)
{
    if (s.sent && !(ctl & 1u)) {   /* the answer before was never read: IEEE 488.2 INTERRUPTED */
        Scpi::error(s.scpi, -410);
        (void)send(s.sync, mInterrupted, 0u, id);
        (void)send(s.async, mAsyncInterrupted, 0u, id);
    }
    s.sent  = false;
    s.msgId = id;
}

/* A message is complete (header, and its payload if it is not data). */
PA_COLD void message(uint8_t ch)
{
    Chan          &c     = s_c[ch];
    const uint8_t  type  = c.hdr[2], ctl = c.hdr[3];
    const uint32_t param = g32(c.hdr + 4);
    if (c.ses == kNone) {
        if (type == mInitialize) {
            initialize(ch);
        } else if (type == mAsyncInitialize) {
            asyncInitialize(ch, (uint16_t)param);
        } else {
            fatal(ch, 3u);
        }
        return;
    }
    Sess &s = s_s[c.ses];
    if (!c.async) {
        switch (type) {
        case mDeviceClearComplete:
            s.clearing = false;
            s.sent     = false;
            (void)send(ch, mDeviceClearAcknowledge, 0u, 0u);
            break;
        case mTrigger: {
            static const uint8_t kTrg[] = {'*', 'T', 'R', 'G'};
            dataHeader(s, ctl, param);
            (void)Scpi::feed(s.scpi, kTrg, sizeof(kTrg), true);
            break;
        }
        case mData:
        case mDataEnd:   /* served by dataIn() */
        case mError:
            break;
        case mFatalError:
            sessEnd(s);
            break;
        default:
            (void)send(ch, mError, 1u, 0u);
            break;
        }
        return;
    }
    switch (type) {
    case mAsyncLock:
        lockMsg(s, c, ctl, param);
        break;
    case mAsyncLockInfo: {
        uint32_t n  = 0u;
        uint8_t  ex = 0u;
        for (const Sess &o : s_s) {
            n += o.used && (o.excl || o.shared) ? 1u : 0u;
            ex = o.used && o.excl ? 1u : ex;
        }
        (void)send(ch, mAsyncLockInfoResponse, ex, n);
        break;
    }
    case mAsyncRemoteLocalControl:   /* no local lockout on this unit: the panel always works */
        (void)send(ch, mAsyncRemoteLocalResponse, 0u, 0u);
        break;
    case mAsyncMaximumMessageSize: {
        uint8_t d[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        p32(d + 4, CFG_HISLIP_MAX_MSG);   /* our answers are smaller than any client limit */
        (void)send(ch, mAsyncMaximumMessageSizeResponse, 0u, 0u, d, sizeof(d));
        break;
    }
    case mAsyncDeviceClear:
        s.clearing = true;
        Scpi::clear(s.scpi);
        (void)send(ch, mAsyncDeviceClearAcknowledge, 0u, 0u);
        break;
    case mAsyncStatusQuery:
        s.sent = s.sent && !(ctl & 1u);   /* the client says "answer read" once, here or with its next data */
        (void)send(ch, mAsyncStatusResponse, Scpi::stb(s.scpi, s.scpi.ready || s.sent), 0u);
        break;
    case mError:
        break;
    case mFatalError:
        sessEnd(s);
        break;
    default:
        (void)send(ch, mError, 1u, 0u);
        break;
    }
}

/* Payload of Data and DataEnd on the synchronous channel, straight into the SCPI line. false = not now. */
PA_COLD bool dataIn(uint8_t ch, Sess &s)
{
    Chan &c = s_c[ch];
    uint8_t  b[64];
    uint32_t n;
    if (s.clearing) {
        n = Net::read(slot(ch), b, c.left < sizeof(b) ? c.left : sizeof(b));
        c.left -= n;
        return n != 0u || c.left == 0u;
    }
    if (Scpi::busy(s.scpi) || !mayRun(s)) {
        return false;
    }
    if (c.left == 0u) {   /* an empty DataEnd: it ends the line that Data began */
        (void)Scpi::feed(s.scpi, b, 0u, true);
    }
    /* one byte at a time up to a line end: what feed() does not take stays in the socket */
    while (c.left && Net::read(slot(ch), b, 1u)) {
        c.left--;
        (void)Scpi::feed(s.scpi, b, 1u, c.left == 0u && c.hdr[2] == mDataEnd);
        if (Scpi::busy(s.scpi)) {
            return false;
        }
    }
    return c.left == 0u;
}

/* One step of a connection's input. true = there may be more. */
PA_COLD bool input(uint8_t ch)
{
    Chan &c = s_c[ch];
    if (c.hdrN < kHdr) {
        if (Net::space(slot(ch)) < 4u * kHdr) {
            return false;   /* answers first */
        }
        c.hdrN = (uint8_t)(c.hdrN + Net::read(slot(ch), c.hdr + c.hdrN, kHdr - c.hdrN));
        if (c.hdrN < kHdr) {
            return false;
        }
        if (c.hdr[0] != 'H' || c.hdr[1] != 'S') {
            fatal(ch, 1u);
            return false;
        }
        c.left = g32(c.hdr + 8) ? 0xFFFFFFFFu : g32(c.hdr + 12);
        c.payN = 0u;
        c.skip = false;
        const bool data = c.ses != kNone && !c.async && (c.hdr[2] == mData || c.hdr[2] == mDataEnd);
        if (c.ses != kNone && !c.async && !s_s[c.ses].asyncOk) {
            fatal(ch, 2u);
            return false;
        }
        if (data && !s_s[c.ses].clearing) {
            dataHeader(s_s[c.ses], c.hdr[3], g32(c.hdr + 4));
        }
        c.skip = !data;
    }
    if (c.left || (!c.skip && c.hdr[2] == mDataEnd && (g32(c.hdr + 8) | g32(c.hdr + 12)) == 0u)) {
        if (!c.skip) {
            if (!dataIn(ch, s_s[c.ses])) {
                return false;
            }
            if (c.left) {
                return true;
            }
        } else {
            uint8_t        b[32];
            const uint32_t n = Net::read(slot(ch), b, c.left < sizeof(b) ? c.left : sizeof(b));
            for (uint32_t i = 0; i < n && c.payN < sizeof(c.pay) - 1u; i++) {
                c.pay[c.payN++] = b[i];
            }
            c.left -= n;
            if (c.left) {
                return n != 0u;
            }
        }
    }
    if (c.skip && c.hdr[2] == mTrigger && c.ses != kNone && !c.async &&
        (Scpi::busy(s_s[c.ses].scpi) || !mayRun(s_s[c.ses]))) {
        return false;   /* after the command before it */
    }
    c.hdrN = 0u;
    message(ch);
    return true;
}

PA_COLD void lockLook(Sess &s)   /* a client waits for the lock */
{
    if (lockTry(s)) {
        s.lockWait = false;
        (void)send(s.async, mAsyncLockResponse, 1u, 0u);
    } else if ((int32_t)(s_ms() - s.lockAt) >= 0) {
        s.lockWait = false;
        (void)send(s.async, mAsyncLockResponse, 0u, 0u);
    }
}

void sessTask(Sess &s)
{
    if (!Scpi::busy(s.scpi) || Services::turn((uint8_t)(Services::kTurnHislip + (&s - s_s)))) {
        Scpi::task(s.scpi);
    }
    if (s.scpi.ready && !s.clearing &&
        send(s.sync, mDataEnd, 0u, s.msgId, s.scpi.out, s.scpi.outN)) {
        Scpi::taken(s.scpi);
        s.sent = true;
    }
    if (!s.asyncOk) {
        return;
    }
    if (s.lockWait) {
        lockLook(s);
    }
    const uint8_t b = Scpi::stb(s.scpi, s.sent);
    if ((b & 64u) && !(s.stbWas & 64u)) {
        if (send(s.async, mAsyncServiceRequest, b, 0u)) {
            s.stbWas = b;
        }
    } else {
        s.stbWas = b;
    }
}

}  // namespace

namespace Hislip {

PA_COLD void begin(Net::Slot first, uint32_t (*ms)())
{
    s_first = first;
    s_ms    = ms;
    for (uint8_t i = 0; i < kSlots; i++) {
        chanReset(i);
    }
}

PA_COLD static void changed(uint8_t ch, bool up)   /* the connection of this slot came or went */
{
    if (s_c[ch].ses != kNone) {   /* one half gone: the session is gone */
        Sess &s = s_s[s_c[ch].ses];
        if (Net::conn(slot(ch)) != s_c[ch].conn && up) {   /* already someone new here: leave that one alone */
            const uint8_t other = s_c[ch].async ? s.sync : s.async;
            if (s.asyncOk || s_c[ch].async) {
                Net::close(slot(other));
                chanReset(other);
            }
            s.used = s.excl = s.shared = s.lockWait = false;
            Scpi::clear(s.scpi);
        } else {
            sessEnd(s);
        }
    }
    chanReset(ch);
    s_c[ch].conn = Net::conn(slot(ch));
}

void task()
{
    for (uint8_t ch = 0; ch < kSlots; ch++) {
        const bool up = Net::open(slot(ch));
        if (s_c[ch].conn != Net::conn(slot(ch)) || (!up && s_c[ch].ses != kNone)) {
            changed(ch, up);
        }
        if (!up) {
            continue;
        }
        for (uint8_t k = 0; k < 4u && Net::open(slot(ch)) && input(ch); k++) {
        }
        if (Net::peerDone(slot(ch))) {
            if (s_c[ch].ses != kNone) {
                sessEnd(s_s[s_c[ch].ses]);
            } else {
                Net::close(slot(ch));
            }
        }
    }
    for (Sess &s : s_s) {
        if (s.used) {
            sessTask(s);
        }
    }
}

bool locked()
{
    for (const Sess &s : s_s) {
        if (s.used && (s.excl || s.shared)) {
            return true;
        }
    }
    return false;
}

PA_COLD uint8_t lockOf(const Scpi::Session &s)
{
    uint8_t r = 0u;
    for (const Sess &o : s_s) {
        if (o.used && (o.excl || o.shared)) {
            r = r == 1u || &o.scpi == &s ? 1u : 2u;
        }
    }
    return r;
}

PA_COLD uint8_t clients()
{
    uint8_t n = 0u;
    for (const Sess &s : s_s) {
        n = (uint8_t)(n + (s.used && s.asyncOk ? 1u : 0u));
    }
    return n;
}

}  // namespace Hislip
