/*
 * net/CardOps.cpp - see CardOps.h.
 */
#include "net/CardOps.h"

#include <string.h>

#include "board_config.h"
#include "net/WebUpdate.h"
#include "pa_cold.h"

namespace {

using WebStore::Res;

enum class St : uint8_t { Idle, Take, Run, Done };
St            s_st;
const void   *s_who;       /* nullptr: the session went away */
WebStore::Req s_req;
uint32_t      s_ms;        /* since when it waits, or is done */
bool          s_fresh;     /* s_ms not set yet */
bool          s_cancel;
uint8_t       s_wait;      /* WebStore::Wait last seen */
CardOps::Got  s_got;

PA_COLD bool begin(const void *who, WebStore::Op op)
{
    if (s_st != St::Idle) {
        return false;
    }
    s_req    = {};
    s_req.op = op;
    s_who    = who;
    s_got    = {Res::Busy, nullptr, nullptr, 0u};
    s_fresh  = true;
    s_cancel = false;
    s_wait   = 0u;
    s_st     = St::Take;
    return true;
}

PA_COLD void release()
{
    WebStore::give(WebStore::kScpiWho);
    s_st = St::Idle;
}

PA_COLD void finish(Res r, const char *why, uint32_t now)
{
    s_got.res = r;
    s_got.why = why;
    s_ms      = now;
    s_st      = St::Done;
    if (s_who == nullptr) {
        release();
    }
}

}  // namespace

namespace CardOps {

bool active() { return s_st != St::Idle; }

PA_COLD bool list(const void *who, uint32_t from)
{
    if (!begin(who, WebStore::Op::List)) {
        return false;
    }
    s_req.off = from;
    s_req.len = CFG_SCPI_LIST * 32u;
    return true;
}

PA_COLD bool remove(const void *who, const char name83[11])
{
    if (!begin(who, WebStore::Op::Remove)) {
        return false;
    }
    memcpy(s_req.name, name83, 11);
    return true;
}

PA_COLD bool done(const void *who, Got &g)
{
    if (s_who == who && s_st != St::Done && s_st != St::Idle) {
        return false;
    }
    g = s_who == who && s_st == St::Done ? s_got : Got{Res::IoError, nullptr, nullptr, 0u};   /* not taken in time: given back */
    return true;
}

PA_COLD void end(const void *who)
{
    if (s_who != who || s_st == St::Idle) {
        return;
    }
    s_who = nullptr;
    if (s_st != St::Run) {   /* a running one ends in run() */
        release();
    }
}

PA_COLD bool unitFile(const char name83[11])
{
    bool mine = WebStore::type83(name83) != nullptr;
    for (const char *p = CFG_FONT_FILE_NAME CFG_PANEL_FILE_NAME "PANELOLDBIN" "FW      PAF" "FWPANEL FLG"; *p != '\0' && !mine; p += 11) {
        mine = memcmp(name83, p, 11) == 0;
    }
    return mine;
}

PA_COLD void run(uint32_t now)
{
    const WebStore::Port *p = WebStore::port();
    if (s_fresh) {
        s_fresh = false;
        s_ms    = now;
    }
    switch (s_st) {
    case St::Take:
        if (p == nullptr) {
            finish(Res::NoCard, nullptr, now);
        } else if (WebUpdate::booting()) {
            finish(Res::Cancelled, "web update", now);
        } else if (WebStore::take(WebStore::kScpiWho) && p->start(s_req)) {
            s_st = St::Run;
        } else if ((uint32_t)(now - s_ms) >= CFG_WEB_QUEUE_MS) {
            finish(Res::Cancelled, WebStore::holder() == WebStore::kUpdWho ? "web update" : "other pages", now);
        }
        break;
    case St::Run: {
        uint32_t  size = 0u, got = 0u;
        const Res r    = p->poll(size, got);
        if (r == Res::Busy) {
            uint32_t      ms = 0u;
            const uint8_t w  = p->queued != nullptr ? p->queued(ms) : 0u;
            s_wait           = w != 0u ? w : s_wait;
            if (w != 0u && !s_cancel && ms >= CFG_WEB_QUEUE_MS && p->cancel != nullptr) {
                p->cancel();   /* poll() then says Cancelled, or the result if it had started */
                s_cancel = true;
            }
            break;
        }
        s_got.buf   = p->buf;
        s_got.bytes = got;
        finish(r, r == Res::Cancelled ? WebStore::waitText(s_wait) : nullptr, now);
        break;
    }
    case St::Done:
        if ((uint32_t)(now - s_ms) >= CFG_SCPI_CARD_MS) {   /* the connection closed: nobody reads it */
            s_who = nullptr;
            release();
        }
        break;
    default:
        break;
    }
}

}  // namespace CardOps
