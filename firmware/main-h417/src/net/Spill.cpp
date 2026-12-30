/*
 * net/Spill.cpp - see Spill.h.
 */
#include "net/Spill.h"

#include "pa_cold.h"

#include <string.h>

#include "board_config.h"

namespace {

constexpr uint32_t kC = CFG_SPILL_CHUNK, kCard = CFG_SPILL_BUFS, kB = kCard + 1u,   /* the last one is the spare: never to or from the card */
                   kHead = 16u, kStart = 128u;   /* kStart: a record starts here only if its header fits: rewrite() */
static_assert(kC % 512u == 0u && CFG_SPILL_RECORD + 4u + kHead <= kC, "a record fits a chunk");
static_assert(kB >= 4u, "filled, sent, and two for the card");
constexpr uint32_t kMagic = 0x4C495053u;

enum class B : uint8_t { Free, Fill, Full, Clean, Write, Read, Gone };   /* Clean: also on the card. Gone: free once its transfer ends */
struct Buf {
    B        st;
    uint32_t chunk, len;
};

Spill::Io    s_io;
uint32_t   (*s_us)();
uint8_t   *(*s_extra)();
uint8_t     *s_spare;            /* nullptr = not ours */
Spill::Stats s_n;
Buf          s_b[kB];
uint8_t     *s_ram;              /* nullptr = not in use */
Net::Slot    s_slot;
uint32_t     s_conn, s_use;      /* s_use: which use of the line wrote a chunk */
uint32_t     s_tail, s_head, s_rd;   /* chunk being filled, chunk being sent, byte in it */
uint32_t     s_recAt, s_recN;    /* the open record: its length word in buffer s_rec, its bytes. It may go on in the next chunk */
int8_t       s_rec;
int8_t       s_fill, s_op;       /* buffers; -1 = none. s_op: the first of s_opN */
bool         s_opWr;
uint8_t      s_opN, s_opGot;     /* its chunks, and those of a write the card has already */
uint32_t     s_opUs;
uint32_t     s_fillAt, s_fillUs; /* the last chunk was filled in this time */
static_assert(CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK + kB < 255u, "places in a byte, chunks in the table");
uint8_t      s_at[256];          /* the place on the card of chunk number % 256, 0xFF = not there */
uint8_t      s_place;            /* the next write goes there */
uint8_t      s_tries;
bool         s_card, s_quit;     /* the card works; the connection is gone, the buffer the card uses is not yet */

uint8_t *at(int8_t k) { return k == (int8_t)kCard ? s_spare : s_ram + (uint32_t)k * kC; }

uint32_t *head(int8_t k) { return reinterpret_cast<uint32_t *>(at(k)); }   /* all of it lies on 4 bytes */

int8_t find(uint32_t chunk)
{
    for (uint32_t k = 0u; k < kB; k++) {
        if (s_b[k].st != B::Free && s_b[k].st != B::Gone && s_b[k].chunk == chunk) {
            return (int8_t)k;
        }
    }
    return -1;
}

/* A free buffer the card can reach, n of them. The one behind the last filled first: chunks that follow each other go to the card in one
 * command. One that was read ahead counts as free: it is still on the card and comes again */
int8_t freeOne(uint32_t &n)
{
    int8_t f = -1;
    n = 0u;
    for (uint32_t k = 0u; k < kCard; k++) {
        if (s_b[k].st == B::Free || (s_b[k].st == B::Clean && s_b[k].chunk - s_head > 1u)) {
            f = f < 0 || s_b[k].st == B::Free ? (int8_t)k : f;
            n++;
        }
    }
    const uint32_t next = (uint32_t)(s_fill + 1) % kCard;
    return s_b[next].st == B::Free ? (int8_t)next : f;
}

void release()   /* nothing waits, no transfer runs */
{
    s_ram  = nullptr;
    s_quit = false;
    (void)s_io.ram(false);
}

/* From flash: once a chunk (CFG_SPILL_CHUNK) or once a lost connection. What is tried again every pass stays in RAM. */
PA_COLD_SEC void drop()   /* all of it */
{
    for (Buf &b : s_b) {
        b.st = B::Free;
    }
    s_fill = -1;
    s_quit = true;
    if (s_op < 0) {
        release();
    } else {
        for (uint8_t i = s_opGot; i < s_opN; i++) {
            s_b[s_op + i].st = B::Gone;
        }
    }
}

PA_COLD_SEC void broken()
{
    s_n.broken++;
    Net::abort(s_slot);   /* a hole in the bytes: the PC opens a new stream */
    drop();
}

PA_COLD_SEC void fill(int8_t f)
{
    if (s_fill >= 0) {
        uint32_t *const h = head(s_fill);
        h[0] = kMagic;
        h[1] = s_use;
        h[2] = s_tail;
        h[3] = s_b[s_fill].len;
        s_b[s_fill].st = B::Full;
        s_tail++;
    }
    s_b[f] = {B::Fill, s_tail, kHead};
    s_at[(uint8_t)s_tail] = 0xFFu;
    s_fill = f;
    const uint32_t now = s_us();
    s_fillUs = now - s_fillAt;
    s_fillAt = now;
}

/* The first chunk of the line that is not in RAM; s_tail = none */
uint32_t missing()
{
    uint32_t c = s_head;
    while (c != s_tail && find(c) >= 0) {
        c++;
    }
    return c;
}

/* The next record is on the card, or its end */
bool gap()
{
    const uint32_t c = missing();
    return c != s_tail && c - s_head < 2u;
}

/* For new samples. With the card's part nearly full two stay free, or come back from a write: what the PC waits for may lie in two chunks there,
 * and without RAM to read them the line stands still */
int8_t newOne()
{
    uint32_t     n;
    const int8_t f = freeOne(n);
    if (n != 0u && (s_io.slots() - 1u > s_tail - s_head + kCard + CFG_SPILL_OP /* or no card */ || n + (s_op >= 0 && s_opWr ? s_opN - s_opGot : 0u) > 2u)) {
        return f;
    }
    return s_spare != nullptr && s_b[kCard].st == B::Free ? (int8_t)kCard : (int8_t)-1;
}

void begin(int8_t k, bool write, uint8_t n)
{
    const B was = s_b[k].st;
    for (uint8_t i = 0u; i < n; i++) {
        s_b[k + i].st = write ? B::Write : B::Read;
    }
    s_op    = k;
    s_opN   = n;
    s_opGot = 0u;
    s_opUs  = s_us();
    s_opWr  = write;
    if (!s_io.start(write, write ? s_place : s_at[(uint8_t)s_b[k].chunk], n, at(k))) {
        s_op = -1;   /* the card is busy with something else: again next pass */
        for (uint8_t i = 0u; i < n; i++) {
            s_b[k + i].st = write ? was : B::Free;
        }
        return;
    }
    if (write) {
        for (uint8_t i = 0u; i < n; i++) {
            s_at[(uint8_t)s_b[k + i].chunk] = s_place++;
        }
    }
}

/* One chunk of the transfer that ended. false = given up, the connection was ended */
PA_COLD_SEC bool endedOne(int8_t k, bool ok)
{
    Buf &b = s_b[k];
    if (b.st == B::Gone) {
        b.st = B::Free;
    } else if (b.st == B::Write) {
        s_n.writes++;
        b.st   = ok ? B::Free : B::Full;
        s_card = ok;   /* it stays here: no more to the card until the line is empty */
    } else {
        s_n.reads++;
        const uint32_t *const h = head(k);
        if (ok && h[0] == kMagic && h[1] == s_use && h[2] == b.chunk && h[3] >= kHead && h[3] <= kC) {
            b.len   = h[3];
            b.st    = B::Clean;
            s_tries = 0u;
        } else {
            b.st = B::Free;
            if (++s_tries >= 3u) {
                return false;
            }
        }
    }
    return true;
}

PA_COLD_SEC void ended(bool ok)
{
    const uint32_t took = s_us() - s_opUs;
    s_n.worstUs = took > s_n.worstUs ? took : s_n.worstUs;
    s_n.fails += ok ? 0u : 1u;
    if (s_opWr) {
        s_n.ops++;
        s_n.writes += s_opGot;
        if (took > s_opN * CFG_SPILL_PAUSE_US) {
            s_n.pauses++;
            s_n.pauseMs += took / 1000u;
        }
    }
    const int8_t  k = s_op;
    const uint8_t n = s_opN;
    bool          good = ok || s_opGot == 0u;   /* what it had is not in RAM any more */
    s_op = -1;
    for (uint8_t i = s_opGot; i < n; i++) {
        good = endedOne((int8_t)(k + i), ok) && good;
    }
    if (!good) {
        broken();
        return;
    }
    if (s_quit) {
        release();
    }
}

PA_COLD_SEC bool use(uint8_t *p, Net::Slot s)
{
    s_ram   = p;
    s_spare = s_extra();
    s_slot  = s;
    s_conn  = Net::conn(s);
    s_head  = s_tail = 0u;
    s_rd    = kHead;
    s_tries = 0u;
    s_card  = true;
    s_use++;
    s_n.times++;
    const int8_t f = newOne();
    if (f >= 0) {
        fill(f);
    }
    return f >= 0;
}

/* All writes lie one behind the other on the card, over all uses. Written so it paused once in 50 commands, in the line, which began at the
 * first place again and again, in every third [V] 12-28, 12-29: that the places are the reason is a guess [I]. Are the next m free? A chunk not sent yet keeps its own */
PA_COLD_SEC bool place(uint32_t m)
{
    if (s_place + m > s_io.slots()) {
        s_place = 0u;
    }
    for (uint32_t c = s_head; c != s_tail; c++) {
        if ((uint32_t)s_at[(uint8_t)c] - s_place < m) {
            return false;
        }
    }
    return true;
}

/* One transfer, if one is needed. The PC waits for what the card has: that first. A write then may pause for 80 ms with the ring empty and the
 * RAM full: 28 frames lost [V] 12-29. Only where the free buffers fill before the card is read to its end, the RAM goes first. Else the
 * newest full chunks go to the card, they are needed last: as many as lie one behind the other, up to CFG_SPILL_OP, in one command. */
void card()
{
    uint32_t     n;
    const int8_t f = freeOne(n);
    if (s_io.slots() == 0u) {
        if (missing() != s_tail) {
            broken();   /* the card is out with a part of the line */
        }
        return;
    }
    int8_t  v = -1;
    uint8_t m = 0u;
    for (uint32_t k = 0u; s_card && k < kCard; k++) {
        uint8_t l = 0u;
        while (l < CFG_SPILL_OP && k + l < kCard && s_b[k + l].st == B::Full && s_b[k + l].chunk != s_head && s_b[k + l].chunk == s_b[k].chunk + l) {
            l++;
        }
        if (l > m || (l != 0u && l == m && s_b[k].chunk > s_b[v].chunk)) {
            v = (int8_t)k;
            m = l;
        }
    }
    const bool wait = gap() && Net::space(s_slot) >= CFG_SPILL_RECORD;
    if (m != 0u && (!wait || f < 0 || (s_tail - s_head) * CFG_SPILL_READ_US > (n + 1u) * s_fillUs) && place(m)) {
        begin(v, true, m);
    } else if (wait && f >= 0) {
        s_b[f] = {B::Read, missing(), 0u};
        begin(f, false, 1u);
    } else if (wait && !s_card) {
        broken();   /* nowhere to read it to, and nothing here can go to the card */
    }
}

void send()
{
    for (;;) {
        const int8_t h = find(s_head);
        if (h < 0 || s_b[h].st == B::Read) {
            return;
        }
        Buf &b = s_b[h];
        uint32_t next = kHead;
        while (s_rd < b.len) {
            uint32_t n;
            memcpy(&n, at(h) + s_rd, 4u);
            if (n > CFG_SPILL_RECORD) {
                broken();
                return;
            }
            const uint32_t here = b.len - s_rd - 4u, k = n < here ? n : here;
            const int8_t   h2 = n > here ? find(s_head + 1u) : h;   /* the rest is in the next chunk */
            if (h2 < 0 || s_b[h2].st == B::Read || Net::space(s_slot) < n) {
                return;
            }
            (void)Net::write(s_slot, at(h) + s_rd + 4u, k);
            if (n > here) {
                (void)Net::write(s_slot, at(h2) + kHead, n - k);
                next += (n - k + 3u) & ~3u;
            }
            s_rd += 4u + ((k + 3u) & ~3u);
        }
        if (h == s_fill) {   /* that was all */
            drop();
            return;
        }
        b.st = b.st == B::Write ? B::Gone : B::Free;
        s_head++;
        s_rd = next;
    }
}

}  // namespace

namespace Spill {

PA_COLD void begin(const Io &io, uint32_t (*us)(), uint8_t *(*extra)())
{
    s_extra = extra;
    s_io = io;
    s_us = us;
    s_op = s_fill = -1;
}

bool on(Net::Slot s) { return s_ram != nullptr && !s_quit && s_slot == s && s_conn == Net::conn(s); }

bool spareBack()
{
    if (s_spare != nullptr && s_ram != nullptr && s_b[kCard].st != B::Free) {
        return false;
    }
    s_spare = nullptr;
    return true;
}

bool take(Net::Slot s)
{
    /* s_quit: empty, only the card is still at the last chunk, up to 81 ms: the other buffers start again at once [V] 12-29 */
    if (s_io.ram == nullptr || (s_ram != nullptr ? !s_quit : s_io.ram(false) == nullptr)) {
        return false;
    }
    uint8_t *const p = s_io.ram(true);
    if (p == nullptr) {
        if (s_ram == nullptr) {
            (void)s_io.ram(false);
        }
        return false;
    }
    s_quit = false;
    return use(p, s);
}

bool brief() { return s_tail - s_head < 2u; }

uint32_t room(uint32_t need)
{
    const uint32_t left = kC - s_b[s_fill].len;
    if (s_io.ram(true) == nullptr) {   /* wanted back: nothing new */
        return 0u;
    }
    if (left >= need + 4u && left >= kStart) {
        return left - 4u;
    }
    const int8_t f = newOne();
    if (f < 0) {
        return 0u;
    }
    if (left < kStart) {
        fill(f);
        return kC - kHead - 4u;
    }
    return left - 4u + kC - kHead;
}

void open()
{
    s_rec   = s_fill;
    s_recAt = s_b[s_fill].len;
    s_recN  = 0u;
    s_b[s_fill].len += 4u;
}

uint32_t write(const void *d, uint32_t n)
{
    uint32_t done = 0u;
    for (;;) {
        Buf           &b = s_b[s_fill];
        const uint32_t k = n - done < kC - b.len ? n - done : kC - b.len;
        memcpy(at(s_fill) + b.len, (const uint8_t *)d + done, k);
        b.len += k;
        done += k;
        s_recN += k;
        const int8_t f = done == n || s_fill != s_rec ? (int8_t)-1 : newOne();
        if (f < 0) {
            return done;
        }
        fill(f);
    }
}

void rewrite(uint32_t back, const void *d, uint32_t n) { memcpy(at(s_rec) + s_recAt + 4u + s_recN - back, d, n); }

void close()
{
    Buf &b = s_b[s_fill];
    memcpy(at(s_rec) + s_recAt, &s_recN, 4u);
    b.len = (b.len + 3u) & ~3u;
    const uint32_t w = waiting();
    s_n.most = w > s_n.most ? w : s_n.most;
}

void cancel()
{
    if (s_fill != s_rec) {
        s_b[s_fill].st = B::Free;
        s_fill         = s_rec;
        s_b[s_fill].st = B::Fill;
        s_tail--;
    }
    s_b[s_fill].len = s_recAt;
}

PA_COLD void lost(bool inUse)
{
    if (!inUse) {
        s_n.away++;
        return;
    }
    uint32_t n;
    (void)freeOne(n);
    s_n.full = {s_n.full.n + 1u, waiting(), s_op < 0 ? 0u : s_us() - s_opUs, (uint8_t)n, (uint8_t)(s_op < 0 ? 0u : s_opWr ? 1u : 2u)};
}

void task()
{
    if (s_ram == nullptr) {
        return;
    }
    if (s_op >= 0) {
        const uint8_t r = s_io.done();
        for (; r >= 4u && s_opGot < r - 4u; s_opGot++) {   /* the card has it: free for new samples while the rest goes, or the card pauses */
            s_b[s_op + s_opGot].st = B::Free;
        }
        if (r - 1u < 2u) {
            ended(r == 1u);
        }
    }
    if (s_ram == nullptr || s_quit) {
        return;
    }
    if (!Net::open(s_slot) || s_conn != Net::conn(s_slot)) {
        drop();
        return;
    }
    send();
    if (s_ram != nullptr && !s_quit && s_op < 0) {
        card();
    }
}

const Stats &stats() { return s_n; }
uint32_t     waiting() { return s_ram == nullptr || s_quit || s_fill < 0 ? 0u : (s_tail - s_head) * kC + s_b[s_fill].len - s_rd; }

}  // namespace Spill
