/*
 * net/Http.cpp - see Http.h. RFC 9112 (HTTP/1.1 messages), RFC 6455 (WebSocket).
 * Every connection is a small state machine moved once per task() pass; nothing waits.
 */
#include "net/Http.h"

#include <string.h>

#include "net/FwUpdate.h"
#include "net/Hislip.h"
#include "net/Scpi.h"
#include "net/Services.h"
#include "net/WebStore.h"
#include "net/WebUpdate.h"
#include "pa_cold.h"
#include "system/Fmt.h"

namespace {

using Http::Method;
using Http::Req;
using Http::WsRx;

enum class St : uint8_t { Req, Answer, File, Upd, UpdAnswer, Fw, WsOpen, Ws, Closing };
enum class Ws : uint8_t { None, Scpi, Stream };

struct Conn {
    uint32_t conn, lastMs, bodyGot;
    bool     live;
    St       st;
    Ws       ws;
    Req      rq;
    char     line[CFG_WEB_LINE];
    uint16_t lineN;
    bool     over, close, used;   /* used: it had an answer */
    uint16_t ansSt;
    const char *ansMsg, *ansWhy;
    uint32_t reqMs;      /* first byte of the request: the headers must be complete CFG_WEB_HDR_MS after it */
    /* a file: phase 0 wants the card buffer, 1 the card reads, 2 the buffer goes out */
    char     name[11];
    uint8_t  phase, why;
    bool     hdrSent, head, cache, cancelled, empty;
    uint32_t off, size, bufAt, bufEnd, waitMs, outMs, swaps;   /* swaps: WebUpdate::stats() as the head went out */
    uint32_t room, roomMax;   /* send ring space last pass and its largest (= nothing in flight) */
    /* a WebSocket */
    WsRx     rx;
    int8_t   sess;
    Services::Stream str;
};

struct WsScpi {
    Scpi::Session s;
    char    *msg;   /* CFG_SCPI_LINE bytes, Services has them in shared RAM */
    uint16_t n, at;
    bool     over, full, checked, used, note;   /* note: it asked to be told of changed settings */
    uint8_t  conn;
    uint32_t since, told, toldMs;
};

Net::Slot s_first;
uint8_t  *s_tx0, *s_wsTx;
uint32_t (*s_ms)();
Conn      s_c[CFG_WEB_SLOTS];
WsScpi    s_sc[CFG_WEB_WS_SCPI];
uint32_t  s_since, s_cards;
int8_t    s_wsOwner = -1;   /* the connection the 16 KB stream ring is lent to */
bool      s_wsIn;           /* and it is in place */
int8_t    s_updConn = -1;   /* the connection waiting for an update answer */
uint32_t  s_updPeer;
uint8_t   s_rot;
bool      s_booted;
Http::Stats s_st;

Net::Slot slotOf(uint8_t i) { return (Net::Slot)(s_first + i); }
uint8_t   who(uint8_t i) { return (uint8_t)(i + 1u); }

/* ---------------------------------------------------------------- answers */

struct Out {
    char     b[420];
    uint16_t n;
    void s(const char *t)
    {
        for (Fmt::Text x(t); *x != '\0' && n < sizeof(b); ++x) {
            b[n++] = *x;
        }
    }
    void u(uint32_t v)
    {
        char     t[11];
        unsigned k = 0;
        do {
            t[k++] = (char)('0' + v % 10u);
            v /= 10u;
        } while (v);
        while (k && n < sizeof(b)) {
            b[n++] = t[--k];
        }
    }
};

const char *reason(uint16_t st)
{
    switch (st) {
    case 100: return "Continue";
    case 101: return "Switching Protocols";
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 409: return "Conflict";
    case 411: return "Length Required";
    case 413: return "Content Too Large";
    case 422: return "Unprocessable Content";
    case 426: return "Upgrade Required";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    case 507: return "Insufficient Storage";
    default:  return "Internal Server Error";
    }
}

PA_COLD void statusLine(Out &o, uint16_t st)
{
    o.s("HTTP/1.1 ");
    o.u(st);
    o.s(" ");
    o.s(reason(st));
    o.s("\r\n");
}

/* a JSON answer; false = no room in the send ring yet */
PA_COLD bool sendJson(uint8_t i, uint16_t st, const char *json)
{
    Conn &c = s_c[i];
    Out   o{};
    statusLine(o, st);
    o.s("Content-Type: application/json\r\nCache-Control: no-store\r\nContent-Length: ");
    o.u((uint32_t)strlen(json));
    o.s(c.close ? "\r\nConnection: close\r\n" : "\r\nConnection: keep-alive\r\n");
    if (st == 503u) {
        o.s("Retry-After: 2\r\n");
    }
    if (st == 426u) {
        o.s("Sec-WebSocket-Version: 13\r\n");
    }
    o.s("\r\n");
    const uint32_t n = (uint32_t)strlen(json);
    if (Net::space(slotOf(i)) < o.n + n) {
        return false;
    }
    (void)Net::write(slotOf(i), o.b, o.n);
    (void)Net::write(slotOf(i), json, n);
    return true;
}

PA_COLD void answer(uint8_t i, uint16_t st, const char *msg)
{
    Conn &c  = s_c[i];
    c.ansSt  = st;
    c.ansMsg = msg;
    c.ansWhy = nullptr;
    c.st     = St::Answer;
    if (st >= 400u) {
        s_st.refused++;
    }
}

PA_COLD void next(uint8_t i)   /* the answer is out: the next request, or close */
{
    Conn &c = s_c[i];
    if (c.close || c.bodyGot < c.rq.clen) {
        Net::close(slotOf(i));
        c.st = St::Closing;
        return;
    }
    Http::reqReset(c.rq);
    c.lineN   = 0u;
    c.over    = false;
    c.bodyGot = 0u;
    c.st      = St::Req;
    c.used    = true;
    c.lastMs  = s_ms();
}

/* ---------------------------------------------------------------- who drives */

int8_t driver()
{
    int8_t d = -1;
    for (uint8_t k = 0; k < CFG_WEB_WS_SCPI; k++) {
        if (s_sc[k].used && (d < 0 || (int32_t)(s_sc[k].since - s_sc[d].since) < 0)) {
            d = (int8_t)k;
        }
    }
    return d;
}

uint32_t driverPeer()
{
    const int8_t d = driver();
    return d < 0 ? 0u : Net::peer(slotOf(s_sc[d].conn));
}

/* ---------------------------------------------------------------- connections */

PA_COLD void endConn(uint8_t i)
{
    Conn &c = s_c[i];
    if (c.ws == Ws::Scpi && c.sess >= 0) {
        Scpi::clear(s_sc[c.sess].s);   /* what it waits for is given back: a bus transfer nobody takes held the bus for all */
        s_sc[c.sess].used = false;
    }
    if (s_updConn == (int8_t)i) {
        WebUpdate::cancel();
        if (WebUpdate::answered()) {
            WebUpdate::taken();
        }
        s_updConn = -1;
    }
    WebStore::give(who(i));
    c.ws   = Ws::None;
    c.sess = -1;
    c.live = false;
}

PA_COLD void openConn(uint8_t i)
{
    Conn &c = s_c[i];
    c.live  = true;
    c.conn  = Net::conn(slotOf(i));
    c.ws    = Ws::None;
    c.sess  = -1;
    c.close = false;
    c.bodyGot = 0u;   /* the last connection may have ended with its body unread: next() would close this one at once */
    Http::reqReset(c.rq);
    next(i);
    c.used  = false;
}

PA_COLD void route(uint8_t i);

bool idleReq(const Conn &c) { return c.lineN == 0u && c.rq.lines == 0u && !c.over; }

/* One idle connection goes per waiting SYN, the longest idle first. A new one that has not asked yet stays CFG_WEB_NEW_MS: a browser
   opens connections ahead and does not repeat a request lost on a new one, so its page loses that file [V] 12-22. */
PA_COLD void makeRoom()
{
    const uint32_t now = s_ms();
    while (Net::waiting() != 0u) {
        int8_t best = -1;
        for (uint8_t i = 0; i < CFG_WEB_SLOTS; i++) {
            const Conn    &c   = s_c[i];
            const uint32_t age = now - c.lastMs;
            if (c.live && c.st == St::Req && c.conn == Net::conn(slotOf(i)) && idleReq(c) && Net::avail(slotOf(i)) == 0u &&
                (c.used || age >= CFG_WEB_NEW_MS) && (best < 0 || age > (uint32_t)(now - s_c[best].lastMs))) {
                best = (int8_t)i;
            }
        }
        if (best < 0) {
            return;   /* none can go yet: looked at again next pass */
        }
        Net::close(slotOf((uint8_t)best));
        s_c[best].st = St::Closing;
    }
}

/* The bytes of a request, some have come */
PA_COLD void reqBytes(uint8_t i, uint32_t now)
{
    Conn           &c    = s_c[i];
    const Net::Slot slot = slotOf(i);
    for (uint8_t blk = 0; blk < 4u && c.st == St::Req; blk++) {   /* 64 B at a time, at most 256 B a pass */
        uint8_t        b[64];
        const uint32_t n    = Net::peek(slot, b, sizeof(b));
        uint32_t       used = 0u;
        while (used < n && c.st == St::Req) {   /* the body after the empty line stays in the ring */
            const uint8_t ch = b[used++];
            if (c.lineN == 0u && c.rq.lines == 0u && !c.over) {
                c.reqMs = now;
            }
            if (ch == '\n') {
                const uint16_t k   = (c.lineN && c.line[c.lineN - 1u] == '\r') ? (uint16_t)(c.lineN - 1u) : c.lineN;
                const bool     end = Http::reqLine(c.rq, c.line, k, c.over);
                c.lineN = 0u;
                c.over  = false;
                if (end) {
                    route(i);
                }
            } else if (c.lineN < CFG_WEB_LINE) {
                c.line[c.lineN++] = (char)ch;
            } else {
                c.over = true;
            }
        }
        Net::skip(slot, used);
        if (n != 0u) {
            c.lastMs = now;
        }
        if (n < sizeof(b)) {
            break;
        }
    }
}

void reqTask(uint8_t i)
{
    Conn           &c    = s_c[i];
    const Net::Slot slot = slotOf(i);
    const uint32_t  now  = s_ms();
    if (Net::avail(slot) != 0u) {
        if (!Services::turn((uint8_t)(Services::kTurnWeb + i))) {
            return;
        }
        reqBytes(i, now);
        if (c.st != St::Req) {
            return;
        }
    }
    const bool idle = idleReq(c);
    if (!idle && (uint32_t)(now - c.reqMs) >= CFG_WEB_HDR_MS) {   /* headers that trickle in hold no slot */
        c.close = true;
        answer(i, 408u, "headers too slow");
        return;
    }
    if (Net::peerDone(slot) || (uint32_t)(now - c.lastMs) >= CFG_WEB_REQ_MS) {
        Net::close(slot);
        c.st = St::Closing;
    }
}

/* ---------------------------------------------------------------- files */

PA_COLD void fileEnd(uint8_t i, bool abortIt)
{
    WebStore::give(who(i));
    if (abortIt) {
        Net::abort(slotOf(i));
        s_c[i].st = St::Closing;
        s_st.stalled++;
    }
}

/* Asks the card for the next piece. false = not yet, or the connection got another answer */
PA_COLD bool fileAsk(uint8_t i, uint32_t now)
{
    Conn                 &c = s_c[i];
    const WebStore::Port *p = WebStore::port();
    if (!WebStore::take(who(i))) {   /* in turn behind other connections and the update */
        if (!c.hdrSent && (uint32_t)(now - c.waitMs) >= CFG_WEB_QUEUE_MS) {
            const bool upd = WebStore::holder() == WebStore::kUpdWho;
            fileEnd(i, false);
            answer(i, 503u, "SD card in use");
            c.ansWhy = upd ? "web update" : "other pages";
            s_st.queued++;
        }
        return false;
    }
    WebStore::Req r{};
    r.op  = c.head ? WebStore::Op::Stat : WebStore::Op::Read;
    r.dir = WebStore::kRoot;
    memcpy(r.name, c.name, 11);
    r.off = c.off & ~511u;   /* whole blocks; the piece starts at off & 511 in the buffer */
    r.len = p->bufBytes;
    if (!p->start(r)) {
        return false;
    }
    c.phase     = 1u;
    c.cancelled = false;
    c.why       = 0u;
    return true;
}

PA_COLD void fileBad(uint8_t i, WebStore::Res res)
{
    Conn &c = s_c[i];
    fileEnd(i, c.hdrSent);   /* mid-file: the length is promised, only a drop says it failed */
    if (c.hdrSent) {
        return;
    }
    if (res == WebStore::Res::NotFound) {
        s_st.notFound++;
    }
    const bool busy = res == WebStore::Res::Cancelled;
    answer(i, res == WebStore::Res::NotFound ? 404u : (busy || res == WebStore::Res::NoCard || res == WebStore::Res::NoVolume) ? 503u : 500u,
           res == WebStore::Res::NotFound ? "no such file" : busy ? "SD card in use" : "SD card");
    c.ansWhy = busy ? WebStore::waitText(c.why) : nullptr;
    s_st.queued += busy ? 1u : 0u;
}

PA_COLD void fileHeader(uint8_t i)
{
    Conn           &c    = s_c[i];
    const Net::Slot slot = slotOf(i);
    Out o{};
    statusLine(o, 200u);
    o.s("Content-Type: ");
    o.s(WebStore::type83(c.name));
    o.s("\r\nContent-Length: ");
    o.u(c.size);
    o.s(c.cache ? "\r\nCache-Control: public, max-age=31536000, immutable" : "\r\nCache-Control: no-cache");
    o.s(c.close ? "\r\nConnection: close\r\n\r\n" : "\r\nConnection: keep-alive\r\n\r\n");
    if (Net::space(slot) >= o.n) {
        (void)Net::write(slot, o.b, o.n);
        c.hdrSent = true;
    }
}

/* A file in pieces of the card buffer. The buffer is held only while the card reads it and while it goes out; a peer
   that stops taking data gives it back after CFG_WEB_HOLD_MS (the rest is read again later), and is dropped after
   CFG_WEB_STALL_MS. Waiting for the card behind a clip or the panel update: 503 with why after CFG_WEB_QUEUE_MS. */
void fileTask(uint8_t i)
{
    Conn                 &c    = s_c[i];
    const Net::Slot       slot = slotOf(i);
    const WebStore::Port *p    = WebStore::port();
    const uint32_t        now  = s_ms();
    const uint32_t        room = Net::space(slot);   /* the peer takes data: its acks free the ring, or it is empty */
    c.roomMax = room > c.roomMax ? room : c.roomMax;
    if (room > c.room || room == c.roomMax) {
        c.outMs = now;
    }
    c.room = room;
    if ((uint32_t)(now - c.outMs) >= CFG_WEB_STALL_MS && c.phase != 1u) {   /* it took nothing this long */
        fileEnd(i, true);
        return;
    }
    if (c.phase == 0u && !fileAsk(i, now)) {
        return;
    }
    if (c.phase == 1u) {
        uint32_t            size = 0u, got = 0u;
        const WebStore::Res res  = p->poll(size, got);
        if (res == WebStore::Res::Busy) {
            uint32_t      ms = 0u;
            const uint8_t w  = p->queued != nullptr ? p->queued(ms) : 0u;
            c.why            = w != 0u ? w : c.why;
            if (w != 0u && !c.hdrSent && !c.cancelled && ms >= CFG_WEB_QUEUE_MS && p->cancel != nullptr) {
                p->cancel();   /* take it back: answered Cancelled below, or its result if it started meanwhile */
                c.cancelled = true;
            }
            return;
        }
        if (res != WebStore::Res::Ok) {
            fileBad(i, res);
            return;
        }
        if (!c.hdrSent) {
            c.swaps = WebUpdate::stats().swaps;
        } else if (size != c.size || c.swaps != WebUpdate::stats().swaps) {   /* another file now: its length is promised already */
            fileEnd(i, true);
            return;
        }
        const uint32_t skip = c.off & 511u, left = size > c.off ? size - c.off : 0u;
        const uint32_t have = got > skip ? got - skip : 0u;   /* got is whole blocks: the tail of the last is not file data */
        c.size   = size;
        c.bufAt  = skip;
        c.bufEnd = skip + (c.head ? 0u : have < left ? have : left);
        c.empty  = c.bufEnd == c.bufAt;
        c.phase  = 2u;
        c.waitMs = now;
    }
    if (!c.hdrSent) {
        fileHeader(i);
    }
    if (c.hdrSent && c.bufAt < c.bufEnd) {
        const uint32_t room = Net::space(slot), left = c.bufEnd - c.bufAt, k = room < left ? room : left;
        if (k != 0u) {
            (void)Net::write(slot, p->buf + c.bufAt, k);
            c.bufAt += k;
            c.off += k;
            s_st.bytes += k;
            c.waitMs = now;
        }
    }
    if (!c.hdrSent || c.bufAt < c.bufEnd) {
        if ((uint32_t)(now - c.waitMs) >= CFG_WEB_HOLD_MS) {   /* the peer is slow: the buffer goes to the next in turn */
            WebStore::give(who(i));
            c.phase  = 0u;
            c.waitMs = now;
            s_st.released++;
        }
        return;
    }
    if (!c.head && c.empty && c.off < c.size) {   /* the card gave no more, and the length is promised */
        fileEnd(i, true);
        return;
    }
    WebStore::give(who(i));
    if (c.head || c.off >= c.size) {
        s_st.files++;
        next(i);
    } else {
        c.phase  = 0u;
        c.waitMs = now;
    }
}

/* ---------------------------------------------------------------- update */

/* While a request writes to the card */
PA_COLD void updPart(uint8_t i)
{
    Conn &c = s_c[i];
    if (c.st == St::Upd) {
        uint8_t b[256];
        for (uint32_t left = CFG_WEB_HASH_PASS; left != 0u;) {   /* all that came, at most this much a pass */
            const uint32_t room = WebUpdate::room(), av = Net::avail(slotOf(i));
            uint32_t       n    = room < av ? room : av;
            n                   = n < left ? n : left;
            n                   = n < sizeof(b) ? n : (uint32_t)sizeof(b);
            if (n == 0u) {
                break;
            }
            n = Net::read(slotOf(i), b, n);
            c.bodyGot += WebUpdate::body(b, n);
            left -= n;
        }
        if (WebUpdate::answered()) {
            c.st = St::UpdAnswer;
        }
    }
    if (c.st == St::UpdAnswer && sendJson(i, WebUpdate::status(), WebUpdate::answer())) {
        WebUpdate::taken();
        s_updConn = -1;
        s_st.updates++;
        next(i);
    }
}

/* ---------------------------------------------------------------- WebSockets */

void wsSend(Net::Slot slot, uint8_t op, const void *d, uint32_t n)
{
    uint8_t h[4] = {(uint8_t)(0x80u | op), (uint8_t)n, 0u, 0u};
    uint8_t hn   = 2u;
    if (n >= 126u) {
        h[1] = 126u;
        h[2] = (uint8_t)(n >> 8);
        h[3] = (uint8_t)n;
        hn   = 4u;
    }
    (void)Net::write(slot, h, hn);
    (void)Net::write(slot, d, n);
}

PA_COLD void wsClose(uint8_t i, uint16_t code)
{
    const uint8_t b[2] = {(uint8_t)(code >> 8), (uint8_t)code};
    if (Net::space(slotOf(i)) >= 4u) {
        wsSend(slotOf(i), 8u, b, 2u);
    }
    Net::close(slotOf(i));
    s_c[i].st = St::Closing;
}

PA_COLD bool wsOpen(uint8_t i)
{
    Conn           &c    = s_c[i];
    const Net::Slot slot = slotOf(i);
    if (c.ws == Ws::Stream && !s_wsIn) {
        if (!Net::setTx(slot, s_wsTx, CFG_WEB_WS_TX)) {
            return false;   /* the last answer is still in flight */
        }
        s_wsIn = true;
    }
    char acc[29];
    Http::wsAccept(c.rq.key, c.rq.keyN, acc);
    Out o{};
    statusLine(o, 101u);
    o.s("Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ");
    o.s(acc);
    o.s("\r\n\r\n");
    if (Net::space(slot) < o.n) {
        return false;
    }
    (void)Net::write(slot, o.b, o.n);
    Http::wsReset(c.rx);
    if (c.ws == Ws::Stream) {
        Services::streamOpen(c.str, slot, true, s_wsTx, CFG_WEB_WS_TX, c.rq.pathN == 11u ? CFG_WEB_WS_GROUP : 1u, c.rq.pathN == 11u && c.rq.path[10] == '6');
    }
    c.st = St::Ws;
    s_st.ws++;
    return true;
}

void scpiTask(uint8_t i)
{
    Conn   &c = s_c[i];
    WsScpi &w = s_sc[c.sess];
    if (w.full && !w.over && w.n == 6u && w.at == 0u && memcmp(w.msg, "NOTIFY", 6u) == 0) {   /* no SCPI: no answer */
        w.note = true;
        w.told = ScpiDev::settingsCount();
        w.full = w.checked = false;
        w.n    = 0u;
    }
    if (w.full && !Scpi::busy(w.s)) {
        if (!w.checked) {
            w.checked = true;
            if (w.over) {
                Scpi::error(w.s, -223, "message over the line size");
                w.at = w.n;
            } else if (driver() != c.sess && !Http::queryOnly(w.msg, w.n)) {
                Scpi::error(w.s, -203, "another page drives the unit");
                w.at = w.n;
            }
        }
        if (w.at < w.n) {
            w.at = (uint16_t)(w.at + Scpi::feed(w.s, (const uint8_t *)w.msg + w.at, (uint32_t)(w.n - w.at), true));
        }
        if (w.at >= w.n) {
            w.full = w.over = w.checked = false;
            w.n = w.at = 0u;
        }
    }
    if (!Scpi::busy(w.s) || Services::turn((uint8_t)(Services::kTurnWeb + i))) {
        Scpi::task(w.s);
    }
    if (w.s.ready) {
        uint32_t n = w.s.outN;
        if (n && w.s.out[n - 1u] == '\n') {
            n--;   /* the message is the line */
        }
        if (Net::space(slotOf(i)) < n + 4u) {
            return;
        }
        wsSend(slotOf(i), 1u, w.s.out, n);
        Scpi::taken(w.s);
    }
    /* A setting changed, at the panel or by another client: told at once, never faster than it can be read back. */
    if (w.note && w.told != ScpiDev::settingsCount() && (uint32_t)(s_ms() - w.toldMs) >= CFG_WEB_NOTE_MS && Net::space(slotOf(i)) >= 3u) {
        w.told   = ScpiDev::settingsCount();
        w.toldMs = s_ms();
        wsSend(slotOf(i), 1u, "!", 1u);
    }
}

/* A close or a ping. true = closed */
PA_COLD bool wsCtl(uint8_t i, uint32_t used)
{
    Conn           &c    = s_c[i];
    const Net::Slot slot = slotOf(i);
    if (c.rx.ctlOp == 8u) {   /* close: answered with its code */
        Net::skip(slot, used);
        if (Net::space(slot) >= 4u) {
            wsSend(slot, 8u, c.rx.ctl, c.rx.ctlN < 2u ? 0u : 2u);
        }
        Net::close(slot);
        c.st = St::Closing;
        return true;
    }
    if (c.rx.ctlOp == 9u && Net::space(slot) >= c.rx.ctlN + 2u) {   /* ping: pong */
        wsSend(slot, 10u, c.rx.ctl, c.rx.ctlN);
    }
    return false;
}

void wsTask(uint8_t i)
{
    Conn           &c    = s_c[i];
    const Net::Slot slot = slotOf(i);
    const bool      hold = c.ws == Ws::Scpi && Hislip::locked();
    for (uint8_t blk = 0; blk < 8u && !hold && c.st == St::Ws; blk++) {   /* 64 B at a time, at most 512 B a pass */
        uint8_t        b[64];
        const uint32_t n    = Net::peek(slot, b, sizeof(b));
        uint32_t       used = 0u;
        while (used < n && c.st == St::Ws && !(c.ws == Ws::Scpi && s_sc[c.sess].full)) {
            uint8_t       d;
            const uint8_t ev = Http::wsIn(c.rx, b[used++], d);   /* one message at a time: the rest stays in the ring */
            if (ev & Http::kWsErr) {
                Net::skip(slot, used);
                wsClose(i, 1002u);
                return;
            }
            if (c.ws == Ws::Scpi) {
                WsScpi &w = s_sc[c.sess];
                if (ev & Http::kWsData) {
                    if (w.n < CFG_SCPI_LINE) {
                        w.msg[w.n++] = (char)d;
                    } else {
                        w.over = true;
                    }
                }
                if ((ev & Http::kWsEnd) && (w.n != 0u || w.over)) {
                    w.full = true;
                }
            }
            if (ev & Http::kWsCtl) {
                if (wsCtl(i, used)) {
                    return;
                }
            }
        }
        Net::skip(slot, used);
        if (used < sizeof(b)) {
            break;
        }
    }
    if (c.ws == Ws::Scpi) {
        scpiTask(i);
    } else {
        Services::streamPump(c.str, slot);
    }
    /* A page that takes nothing we send: its ring stays full. Dropped after CFG_WEB_STALL_MS, so a stalled
       /ws/scpi driver lets the next page drive and a stalled stream frees its slot. */
    const uint32_t room = Net::space(slot), now = s_ms();
    c.roomMax = room > c.roomMax ? room : c.roomMax;
    if (room > c.room || room == c.roomMax) {
        c.outMs = now;
    }
    c.room = room;
    if ((uint32_t)(now - c.outMs) >= CFG_WEB_STALL_MS) {
        s_st.stalled++;
        Net::abort(slot);
        c.st = St::Closing;
        return;
    }
    if (Net::peerDone(slot)) {
        Net::close(slot);
        c.st = St::Closing;
    }
}

/* ---------------------------------------------------------------- routing */

PA_COLD void routeWs(uint8_t i, bool scpi)
{
    Conn &c = s_c[i];
    const Req &r = c.rq;
    if (r.method != Method::Get || !r.upgrade || !r.connUpgrade || r.keyN != 24u) {
        answer(i, 400u, "WebSocket handshake expected");
        return;
    }
    if (!r.wsV13) {
        answer(i, 426u, "WebSocket version 13 only");
        return;
    }
    if (scpi) {
        int8_t k = -1;
        for (uint8_t j = 0; j < CFG_WEB_WS_SCPI && k < 0; j++) {
            k = s_sc[j].used ? (int8_t)-1 : (int8_t)j;
        }
        if (k < 0) {
            answer(i, 503u, "all /ws/scpi sessions in use");
            return;
        }
        WsScpi &w = s_sc[k];
        w.used    = true;
        w.conn    = i;
        w.since   = ++s_since;
        w.n = w.at = 0u;
        w.full = w.over = w.checked = w.note = false;
        Scpi::reset(w.s);
        c.sess = k;
        c.ws   = Ws::Scpi;
    } else {
        if (s_wsOwner >= 0) {
            answer(i, 503u, "one /ws/stream at a time");
            return;
        }
        s_wsOwner = (int8_t)i;
        s_wsIn    = false;
        c.ws      = Ws::Stream;
    }
    c.room    = 0u;
    c.roomMax = 0u;
    c.outMs   = s_ms();
    c.st      = St::WsOpen;
}

/* a card write: who may ask, one at a time, then WebUpdate runs it */
PA_COLD void startUpdate(uint8_t i, WebUpdate::Kind k, const char *np)
{
    Conn      &c = s_c[i];
    const Req &r = c.rq;
    /* the driver: the page holding /ws/scpi first, and every PC on port 5025 or HiSLIP; none = anyone may update */
    const uint32_t peer = Net::peer(slotOf(i)), drv = driverPeer();
    bool           any  = drv != 0u, mine = drv == peer;
    mine = Services::scpiPeer(peer, any) || mine;
    if (any && !mine) {
        answer(i, 409u, "another client drives the unit");
        return;
    }
    if (s_updConn >= 0) {
        answer(i, 409u, "an update request runs");
        return;
    }
    if (WebUpdate::staging() && s_updPeer != peer) {
        answer(i, 409u, "another PC is updating");
        return;
    }
    if ((k == WebUpdate::Kind::Begin || k == WebUpdate::Kind::File || k == WebUpdate::Kind::Put) && !r.hasLen) {
        answer(i, 411u, "Content-Length needed");
        return;
    }
    s_updConn = (int8_t)i;
    if (!WebUpdate::start(k, np, r.hasLen ? r.clen : 0u)) {
        c.st = St::UpdAnswer;
        return;
    }
    s_updPeer = peer;
    c.st      = St::Upd;
    if (r.expect100 && Net::space(slotOf(i)) >= 25u) {
        (void)Net::write(slotOf(i), "HTTP/1.1 100 Continue\r\n\r\n", 25u);
    }
}

PA_COLD void routeUpdate(uint8_t i, const char *sub, uint8_t n)
{
    Conn      &c = s_c[i];
    const Req &r = c.rq;
    WebUpdate::Kind k;
    char  name[11];
    const char *np = nullptr;
    if (n == 5u && memcmp(sub, "begin", 5) == 0 && r.method == Method::Post) {
        k = WebUpdate::Kind::Begin;
    } else if (n == 6u && memcmp(sub, "commit", 6) == 0 && r.method == Method::Post) {
        k = WebUpdate::Kind::Commit;
    } else if (n == 5u && memcmp(sub, "abort", 5) == 0 && r.method == Method::Post) {
        k = WebUpdate::Kind::Abort;
    } else if (n > 5u && memcmp(sub, "file/", 5) == 0 && (r.method == Method::Put || r.method == Method::Post)) {
        k = WebUpdate::Kind::File;
        if (!WebStore::name83(sub + 5, n - 5u, name)) {
            answer(i, 400u, "file name is not 8.3");
            return;
        }
        np = name;
    } else {
        const bool known = (n == 5u && (memcmp(sub, "begin", 5) == 0 || memcmp(sub, "abort", 5) == 0)) ||
                           (n == 6u && memcmp(sub, "commit", 6) == 0) || (n > 5u && memcmp(sub, "file/", 5) == 0);
        answer(i, known ? 405u : 404u, known ? "wrong method" : "no such update step");
        return;
    }
    startUpdate(i, k, np);
}

/* GET /api/fw, POST /api/fw/check, start/<1 main + 2 panel, 4 loader>, back, seen. The file itself: PUT /api/file/FW.PAF */
PA_COLD void routeFw(uint8_t i, const char *sub, uint8_t n)
{
    Conn       &c  = s_c[i];
    const Req  &r  = c.rq;
    const char *no = nullptr;
    if (n != 0u) {
        uint32_t   any  = driverPeer();
        const uint32_t peer = Net::peer(slotOf(i));
        bool       drv  = any != 0u;
        const bool mine = Services::scpiPeer(peer, drv) || any == peer;
        if (r.method != Method::Post) {
            answer(i, 405u, "POST only");
            return;
        }
        if (drv && !mine) {
            answer(i, 409u, "another client drives the unit");
            return;
        }
        if (n == 6u && memcmp(sub, "/check", 6) == 0) {
            no = FwUpdate::check();
        } else if (n == 8u && memcmp(sub, "/start/", 7) == 0 && sub[7] >= '1' && sub[7] <= '4') {
            no = FwUpdate::start((uint8_t)(sub[7] - '0'));
        } else if (n == 5u && memcmp(sub, "/back", 5) == 0) {
            no = FwUpdate::back();
        } else if (n == 5u && memcmp(sub, "/seen", 5) == 0) {
            FwUpdate::seen();
        } else {
            answer(i, 404u, "no such firmware step");
            return;
        }
    } else if (r.method != Method::Get) {
        answer(i, 405u, "GET only");
        return;
    }
    if (no != nullptr) {
        answer(i, 409u, no);
        return;
    }
    c.st = St::Fw;
}

PA_COLD void route(uint8_t i)
{
    Conn      &c = s_c[i];
    const Req &r = c.rq;
    s_st.requests++;
    c.close = r.connClose || (r.http10 && !r.connKeep);
    if (r.bad) {
        c.close = true;
        answer(i, 400u, "bad request");
        return;
    }
    if (r.chunked) {
        c.close = true;
        answer(i, 501u, "chunked bodies are not taken");
        return;
    }
    if (((r.pathN > 5u && memcmp(r.path, "/api/", 5) == 0) || (r.pathN > 4u && memcmp(r.path, "/ws/", 4) == 0)) &&
        !Http::sameSite(r, Net::host())) {   /* here, so that a path added later has it too */
        answer(i, 403u, "page of another site");
        return;
    }
    if (r.pathN > 12u && memcmp(r.path, "/api/update/", 12) == 0) {
        routeUpdate(i, r.path + 12, (uint8_t)(r.pathN - 12u));
        return;
    }
    if (r.pathN >= 7u && memcmp(r.path, "/api/fw", 7) == 0 && (r.pathN == 7u || r.path[7] == '/')) {
        routeFw(i, r.path + 7, (uint8_t)(r.pathN - 7u));
        return;
    }
    if (r.pathN > 10u && memcmp(r.path, "/api/file/", 10) == 0) {
        char name[11];
        if (r.method != Method::Put) {
            answer(i, 405u, "PUT only");
        } else if (r.longPath || !WebStore::name83(r.path + 10, (size_t)(r.pathN - 10u), name)) {
            answer(i, 400u, "file name is not 8.3");
        } else {
            startUpdate(i, WebUpdate::Kind::Put, name);
        }
        return;
    }
    if (r.pathN == 8u && memcmp(r.path, "/ws/scpi", 8) == 0) {
        routeWs(i, true);
        return;
    }
    if ((r.pathN == 10u || (r.pathN == 11u && (r.path[10] == '5' || r.path[10] == '6'))) && memcmp(r.path, "/ws/stream", 10) == 0) {
        routeWs(i, false);
        return;
    }
    if (r.method != Method::Get && r.method != Method::Head) {
        answer(i, r.method == Method::Other ? 501u : 405u, "GET or HEAD only");
        return;
    }
    const bool root = r.pathN <= 1u;
    if (r.longPath || r.path[0] != '/' ||
        !WebStore::name83(root ? "INDEX.HTM" : r.path + 1, root ? 9u : (size_t)(r.pathN - 1u), c.name) ||
        WebStore::type83(c.name) == nullptr) {
        s_st.notFound++;
        answer(i, 404u, "no such file");
        return;
    }
    if (WebStore::port() == nullptr || WebUpdate::booting()) {
        answer(i, 503u, WebStore::port() ? "finishing an update" : "no SD card side");
        return;
    }
    const bool fixed = memcmp(c.name, "INDEX   HTM", 11) == 0 || memcmp(c.name, "PA      VER", 11) == 0;
    c.cache   = r.cacheQ && !fixed;
    c.head    = r.method == Method::Head;
    c.off     = 0u;
    c.size    = 0u;
    c.phase   = 0u;
    c.waitMs  = s_ms();
    c.outMs   = s_ms();
    c.room    = 0u;
    c.roomMax = 0u;
    c.hdrSent = false;
    c.lastMs  = s_ms();
    c.st      = St::File;
}

PA_COLD void errorOut(uint8_t i)   /* until its answer fits into the send ring */
{
    Conn &c = s_c[i];
    char  j[96];
    Out   o{};
    o.s("{\"ok\":false,\"error\":\"");
    o.s(c.ansMsg);
    if (c.ansWhy != nullptr) {
        o.s(": ");
        o.s(c.ansWhy);
    }
    o.s("\"}");
    memcpy(j, o.b, o.n < sizeof(j) - 1u ? o.n : sizeof(j) - 1u);
    j[o.n < sizeof(j) - 1u ? o.n : sizeof(j) - 1u] = '\0';
    if (sendJson(i, c.ansSt, j)) {
        next(i);
    }
}

PA_COLD void fwAnswer(uint8_t i)   /* until it fits into the send ring */
{
    if (sendJson(i, 200u, FwUpdate::status())) {
        next(i);
    }
}

void connTask(uint8_t i)
{
    Conn           &c    = s_c[i];
    const Net::Slot slot = slotOf(i);
    if (!Net::open(slot)) {
        if (c.live) {
            endConn(i);
        }
        return;
    }
    if (!c.live || c.conn != Net::conn(slot)) {
        if (c.live) {
            endConn(i);
        }
        openConn(i);
    }
    switch (c.st) {
    case St::Req:
        reqTask(i);
        break;
    case St::Answer:
        errorOut(i);
        break;
    case St::File:
        fileTask(i);
        break;
    case St::Upd:
    case St::UpdAnswer:
        updPart(i);
        break;
    case St::Fw:
        fwAnswer(i);
        break;
    case St::WsOpen:
        if (Services::turn((uint8_t)(Services::kTurnWeb + i))) {   /* SHA-1 */
            (void)wsOpen(i);
        }
        if (c.st == St::WsOpen && (uint32_t)(s_ms() - c.outMs) >= CFG_WEB_STALL_MS) {   /* takes nothing: as in wsTask() */
            s_st.stalled++;
            Net::abort(slot);
            c.st = St::Closing;
        }
        break;
    case St::Ws:
        wsTask(i);
        break;
    default:
        break;
    }
}

/* The page's stream goes on, or its 16 KB ring goes back to the connection's own once that is gone */
__attribute__((noinline)) void streamConn(bool pump)
{
    if (s_wsOwner < 0) {
        return;
    }
    const uint8_t   i    = (uint8_t)s_wsOwner;
    Conn           &c    = s_c[i];
    const Net::Slot slot = slotOf(i);
    if (c.live && c.ws == Ws::Stream && c.conn == Net::conn(slot) && Net::open(slot)) {
        if (pump && c.st == St::Ws) {
            Services::streamPump(c.str, slot);
        }
        return;
    }
    if (pump) {
        return;
    }
    if (!s_wsIn || Services::streamRing(slot, s_tx0 + (uint32_t)i * CFG_WEB_TX, CFG_WEB_TX)) {
        s_wsOwner = -1;
        s_wsIn    = false;
    }
}

}  // namespace

namespace Http {

PA_COLD void begin(Net::Slot first, uint8_t *tx0, uint8_t *wsTx, char *wsMsg, uint32_t (*ms)())
{
    s_first = first;
    s_tx0   = tx0;
    s_wsTx  = wsTx;
    for (uint8_t k = 0u; k < CFG_WEB_WS_SCPI; k++) {
        s_sc[k].msg = wsMsg + (uint32_t)k * CFG_SCPI_LINE;
    }
    s_ms    = ms;
    for (Conn &c : s_c) {
        c.live = false;
        c.sess = -1;
    }
    WebUpdate::begin(ms);
}

void pump() { streamConn(true); }

void task()
{
    const WebStore::Port *p = WebStore::port();
    if (p != nullptr) {   /* at start and each time a card comes: an update cut by a power loss or a pull is finished first */
        const uint32_t cards = p->cards != nullptr ? p->cards() : 0u;
        if ((!s_booted || cards != s_cards) && WebUpdate::boot()) {
            s_booted = true;
            s_cards  = cards;
        }
    }
    WebUpdate::task();
    streamConn(false);
    if (Net::waiting() != 0u) {
        makeRoom();
    }
    for (uint8_t k = 0; k < CFG_WEB_SLOTS; k++) {   /* another connection first each pass */
        connTask((uint8_t)((s_rot + k) % CFG_WEB_SLOTS));
    }
    s_rot = (uint8_t)((s_rot + 1u) % CFG_WEB_SLOTS);
}

PA_COLD bool streaming() { return s_wsOwner >= 0 && s_wsIn && s_c[s_wsOwner].st == St::Ws; }

PA_COLD uint8_t drives(const Scpi::Session &s)
{
    const int8_t d = driver();
    return d < 0 ? 0u : &s_sc[d].s == &s ? 1u : 2u;
}

PA_COLD uint8_t scpiClients()
{
    uint8_t n = 0;
    for (const WsScpi &w : s_sc) {
        n = (uint8_t)(n + (w.used ? 1u : 0u));
    }
    return n;
}

const Stats &stats() { return s_st; }

bool busy()
{
    bool b = false;
    for (const Conn &c : s_c) {
        b = b || c.live;
    }
    return b;
}

}  // namespace Http
