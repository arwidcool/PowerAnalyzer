/*
 * net/Spill.cpp - see Spill.h.
 */
#include "net/Spill.h"

#include "pa_cold.h"

#include <string.h>

#include "board_config.h"

namespace {

constexpr uint32_t kC = CFG_SPILL_CHUNK, kB = CFG_SPILL_BUFS, kHead = 16u;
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
Spill::Stats s_n;
Buf          s_b[kB];
uint8_t     *s_ram;              /* nullptr = not in use */
Net::Slot    s_slot;
uint32_t     s_conn, s_use;      /* s_use: which use of the line wrote a chunk */
uint32_t     s_tail, s_head, s_rd;   /* chunk being filled, chunk being sent, byte in it */
uint32_t     s_recAt;            /* the open record's length word */
int8_t       s_fill, s_op;       /* buffers; -1 = none. s_op: the first of s_opN */
uint8_t      s_opN;
uint32_t     s_opUs;
uint8_t      s_tries;
bool         s_card, s_quit;     /* the card works; the connection is gone, the buffer the card uses is not yet */

uint8_t *at(int8_t k) { return s_ram + (uint32_t)k * kC; }

int8_t find(uint32_t chunk)
{
    for (uint32_t k = 0u; k < kB; k++) {
        if (s_b[k].st != B::Free && s_b[k].st != B::Gone && s_b[k].chunk == chunk) {
            return (int8_t)k;
        }
    }
    return -1;
}

/* The one behind the last filled if it is free: chunks that follow each other then go to the card in one command */
int8_t freeOne(uint32_t &n)
{
    int8_t f = -1;
    n = 0u;
    for (uint32_t k = 0u; k < kB; k++) {
        if (s_b[k].st == B::Free) {
            f = (int8_t)k;
            n++;
        }
    }
    const uint32_t next = (uint32_t)(s_fill + 1) % kB;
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
        for (uint8_t i = 0u; i < s_opN; i++) {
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
        uint32_t h[4] = {kMagic, s_use, s_tail, s_b[s_fill].len};
        memcpy(at(s_fill), h, sizeof(h));
        s_b[s_fill].st = B::Full;
        s_tail++;
    }
    s_b[f] = {B::Fill, s_tail, kHead};
    s_fill = f;
}

/* No buffer free: one that was read ahead, the one needed last. It is still on the card and comes again. Without this the card's longest
 * pause, 78 ms, met a line that had filled its RAM with such copies: 14 frames lost in 18 minutes [V] 12-29 */
int8_t giveUp()
{
    int8_t v = -1;
    for (uint32_t k = 0u; k < kB; k++) {
        if (s_b[k].st == B::Clean && s_b[k].chunk != s_head && (v < 0 || s_b[k].chunk > s_b[v].chunk)) {
            v = (int8_t)k;
        }
    }
    return v;
}

bool newFill()
{
    uint32_t n;
    int8_t   f = freeOne(n);
    /* In a pause of the card only, and with the line under half: read again is card time, and one that is just busy or nearly full has none */
    if (f < 0 && s_op >= 0 && s_us() - s_opUs > CFG_SPILL_PAUSE_US && s_tail - s_head < s_io.slots() / 2u) {
        f = giveUp();
    }
    if (f < 0 || s_io.ram(true) == nullptr) {   /* wanted back: nothing new */
        return false;
    }
    fill(f);
    return true;
}

void begin(int8_t k, bool write, uint8_t n)
{
    const B was = s_b[k].st;
    for (uint8_t i = 0u; i < n; i++) {
        s_b[k + i].st = write ? B::Write : B::Read;
    }
    s_op   = k;
    s_opN  = n;
    s_opUs = s_us();
    if (!s_io.start(write, s_b[k].chunk % s_io.slots(), n, at(k))) {
        s_op = -1;   /* the card is busy with something else: again next pass */
        for (uint8_t i = 0u; i < n; i++) {
            s_b[k + i].st = write ? was : B::Free;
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
        uint32_t h[4];
        memcpy(h, at(k), sizeof(h));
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
    if (s_b[s_op].st == B::Write) {
        s_n.ops++;
        if (took > s_opN * CFG_SPILL_PAUSE_US) {
            s_n.pauses++;
            s_n.pauseMs += took / 1000u;
        }
    }
    const int8_t  k = s_op;
    const uint8_t n = s_opN;
    bool          good = true;
    s_op = -1;
    for (uint8_t i = 0u; i < n; i++) {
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

PA_COLD_SEC void use(uint8_t *p, Net::Slot s)
{
    s_ram   = p;
    s_slot  = s;
    s_conn  = Net::conn(s);
    s_head  = s_tail = 0u;
    s_rd    = kHead;
    s_tries = 0u;
    s_card  = true;
    s_use++;
    s_n.times++;
}

/* Do these two lie one behind the other, in RAM and on the card? */
bool pair(uint32_t k, uint32_t c) { return k + 1u < kB && (c + 1u) % s_io.slots() != 0u; }

/* One transfer, if one is needed. The newest full chunk goes to the card: it is needed last. Two in one command where they follow each
 * other: the card pauses by the command, up to 81 ms and more than once in a row, and what waited goes out twice as fast behind it. */
void card()
{
    uint32_t     n;
    const int8_t f = freeOne(n), h = find(s_head);
    if (s_io.slots() == 0u) {
        if (h < 0) {
            broken();   /* the card is out with a part of the line */
        }
        return;
    }
    const auto full = [](uint32_t k) { return s_b[k].st == B::Full && s_b[k].chunk != s_head && s_b[k].chunk - s_head < s_io.slots(); };
    int8_t v = -1, w = -1;   /* the newest alone, and of a pair */
    for (uint32_t k = 0u; s_card && k < kB; k++) {
        if (!full(k)) {
            continue;
        }
        v = v < 0 || s_b[k].chunk > s_b[v].chunk ? (int8_t)k : v;
        if (pair(k, s_b[k].chunk) && full(k + 1u) && s_b[k + 1u].chunk == s_b[k].chunk + 1u && (w < 0 || s_b[k].chunk > s_b[w].chunk)) {
            w = (int8_t)k;
        }
    }
    if (n <= CFG_SPILL_LOW && (h >= 0 || n < 2u) && (w >= 0 || (v >= 0 && n < CFG_SPILL_LOW))) {
        begin(w >= 0 ? w : v, true, w >= 0 ? 2u : 1u);
        return;
    }
    if (f < 0) {
        return;
    }
    uint32_t c = s_head;
    while (c != s_tail && find(c) >= 0) {
        c++;
    }
    if (c != s_tail && (c == s_head || n > 3u)) {   /* the one to send next; others ahead of time while there is plenty */
        const uint32_t g = (uint32_t)f;
        const bool two = n > 4u && pair(g, c) && s_b[g + 1u].st == B::Free && c + 1u != s_tail && find(c + 1u) < 0;
        s_b[g] = {B::Read, c, 0u};
        if (two) {
            s_b[g + 1u] = {B::Read, c + 1u, 0u};
        }
        begin((int8_t)g, false, two ? 2u : 1u);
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
        while (s_rd < b.len) {
            uint32_t n;
            memcpy(&n, at(h) + s_rd, 4u);
            if (n > CFG_SPILL_RECORD) {
                broken();
                return;
            }
            if (Net::space(s_slot) < n) {
                return;
            }
            (void)Net::write(s_slot, at(h) + s_rd + 4u, n);
            s_rd += 4u + ((n + 3u) & ~3u);
        }
        if (h == s_fill) {   /* that was all */
            drop();
            return;
        }
        b.st = b.st == B::Write ? B::Gone : B::Free;
        s_head++;
        s_rd = kHead;
    }
}

}  // namespace

namespace Spill {

PA_COLD void begin(const Io &io, uint32_t (*us)())
{
    s_io = io;
    s_us = us;
    s_op = s_fill = -1;
}

bool on(Net::Slot s) { return s_ram != nullptr && !s_quit && s_slot == s && s_conn == Net::conn(s); }

bool take(Net::Slot s)
{
    if (s_ram != nullptr && s_quit) {   /* empty, only the card is still at the last chunk, up to 81 ms: the other buffers start again at once [V] 12-29 */
        if (s_io.ram(true) == nullptr) {
            return false;
        }
        s_quit = false;
        use(s_ram, s);
        return newFill();
    }
    if (s_io.ram == nullptr || s_ram != nullptr || s_io.ram(false) == nullptr) {
        return false;
    }
    uint8_t *const p = s_io.ram(true);
    if (p == nullptr) {
        (void)s_io.ram(false);
        return false;
    }
    use(p, s);
    return newFill();
}

bool brief() { return s_tail - s_head < 4u; }

uint32_t room(uint32_t need)
{
    if (kC - s_b[s_fill].len < need + 4u && !newFill()) {
        return 0u;
    }
    return s_io.ram(true) == nullptr ? 0u : kC - s_b[s_fill].len - 4u;
}

void open()
{
    s_recAt = s_b[s_fill].len;
    s_b[s_fill].len += 4u;
}

uint32_t write(const void *d, uint32_t n)
{
    Buf           &b = s_b[s_fill];
    const uint32_t k = n < kC - b.len ? n : kC - b.len;
    memcpy(at(s_fill) + b.len, d, k);
    b.len += k;
    return k;
}

void rewrite(uint32_t back, const void *d, uint32_t n) { memcpy(at(s_fill) + s_b[s_fill].len - back, d, n); }

void close()
{
    Buf           &b = s_b[s_fill];
    const uint32_t n = b.len - s_recAt - 4u;
    memcpy(at(s_fill) + s_recAt, &n, 4u);
    b.len = (b.len + 3u) & ~3u;
    const uint32_t w = waiting();
    s_n.most = w > s_n.most ? w : s_n.most;
}

void cancel() { s_b[s_fill].len = s_recAt; }

PA_COLD void lost(bool inUse)
{
    if (!inUse) {
        s_n.away++;
        return;
    }
    uint32_t n;
    (void)freeOne(n);
    s_n.full = {s_n.full.n + 1u, waiting(), s_op < 0 ? 0u : s_us() - s_opUs, (uint8_t)n, (uint8_t)(s_op < 0 ? 0u : s_b[s_op].st == B::Read ? 2u : 1u)};
}

void task()
{
    if (s_ram == nullptr) {
        return;
    }
    if (s_op >= 0) {
        const uint8_t r = s_io.done();
        if (r != 0u) {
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
