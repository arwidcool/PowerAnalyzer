/*
 * test/net/net_sim.h - part of net_tap.cpp: "net_tap sim". The same stack and stream code, but the clock and the PC are
 * modelled, so the load of this computer cannot change a result. The PC reads port 5026 at once, keeps segments that come
 * early, sends an ACK for every second segment and holds a single one back 40 ms, as Windows and Linux do.
 */
#pragma once

namespace Sim {

constexpr uint32_t kPc = 0x0A090001u, kUnit = 0x0A090032u;
constexpr uint64_t kAir = 60u, kHold = 40000u;   /* us one way; a delayed ACK */

std::multimap<uint64_t, std::vector<uint8_t>> s_toPc, s_toUnit;
std::map<uint32_t, std::vector<uint8_t>>      s_early;   /* by offset from s_next */
std::vector<uint8_t> s_got;
uint32_t s_next, s_mySeq, s_pending;
uint64_t s_ackAt;
uint16_t s_port = 40000u;
bool     s_up;
uint64_t s_lateTo;           /* ACKs sent before this arrive at this time */
uint32_t s_lateIdle;         /* us more on each ACK of an idle header */
/* what arrived */
uint32_t s_lined;            /* frames that carried the logic lines */
uint32_t s_frames, s_bad, s_gaps, s_untold, s_cur, s_seq, s_runNo;
bool     s_have;
std::vector<uint64_t> s_resent;   /* times the first unacknowledged byte went out */
uint64_t s_pcTo;             /* the PC stands still until then, what arrives waits and is then taken at once */
uint32_t s_turn;             /* us the PC takes to answer: a busy one, 0.1 to 3 ms */
uint32_t s_watch;
bool     s_watching;
uint32_t s_copyUs;           /* one frame copy takes this long, the samples go on */

uint32_t sum(const uint8_t *p, size_t n, uint32_t s)
{
    for (size_t i = 0; i < n; i++) {
        s += (i & 1u) ? p[i] : (uint32_t)p[i] << 8;
    }
    return s;
}
uint16_t fold(uint32_t s)
{
    while (s >> 16) {
        s = (s & 0xFFFFu) + (s >> 16);
    }
    return (uint16_t)~s;
}
void b16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
void b32(uint8_t *p, uint32_t v) { b16(p, v >> 16); b16(p + 2, v); }

void pcSend(uint8_t flags, uint64_t extra = 0u)
{
    const bool syn = (flags & 2u) != 0u;
    const uint32_t tl = syn ? 24u : 20u;
    std::vector<uint8_t> f(60u, 0u);
    const uint8_t unit[6] = {0x02, 0x11, 0x22, 0x33, 0x1a, 0x2b}, pc[6] = {2, 0, 0, 0, 0, 1};
    memcpy(&f[0], unit, 6);
    memcpy(&f[6], pc, 6);
    f[12] = 8u;
    uint8_t *i = &f[14], *t = &f[34];
    i[0] = 0x45u;
    b16(i + 2, 20u + tl);
    i[8] = 64u;
    i[9] = 6u;
    b32(i + 12, kPc);
    b32(i + 16, kUnit);
    b16(i + 10, fold(sum(i, 20u, 0u)));
    b16(t, s_port);
    b16(t + 2, 5026u);
    b32(t + 4, s_mySeq);
    b32(t + 8, syn ? 0u : s_next);
    t[12] = (uint8_t)(tl << 2);
    t[13] = flags;
    b16(t + 14, 65535u);
    if (syn) {
        t[20] = 2u;
        t[21] = 4u;
        b16(t + 22, 1460u);
    }
    b16(t + 16, fold(sum(t, tl, sum(i + 12, 8u, 6u + tl))));
    f.resize(34u + tl);
    f.resize(60u);
    const uint64_t at = us64() + kAir + s_turn + extra;
    s_toUnit.emplace(at < s_lateTo ? s_lateTo : at, f);
}

/* A packed frame (net/Pack.h) back to a plain one */
std::vector<uint8_t> plain(const uint8_t *p)
{
    uint32_t h[22];
    memcpy(h, p, sizeof(h));
    const uint32_t n = h[6] & 0xFFFFu, ln = h[6] >> 24 ? n / 2u : 0u, fo = 88u + 2u * n;
    std::vector<uint8_t> o(p, p + 88);
    o.resize(fo + n + ln);
    const uint8_t *r = p + h[14];
    const auto words = [&](uint32_t to, uint32_t cnt, uint32_t lag) {
        for (uint32_t k = 0u, m = 0u; k < cnt; k++) {
            if (k % 32u == 0u) {
                memcpy(&m, r, 4);
                r += 4;
            }
            if (m >> (k % 32u) & 1u) {
                memcpy(&o[to + 4u * k], r, 4);
                r += 4;
            } else if (k >= lag) {
                memcpy(&o[to + 4u * k], &o[to + 4u * (k - lag)], 4);
            }
        }
    };
    words(fo, n / 4u, 25u);
    words(fo + n, ln / 4u, 1u);
    s_bad += r != p + h[2];   /* every byte used */
    uint16_t was[8] = {};
    r = p + h[13];
    for (uint32_t k = 0u; k < n;) {
        const uint32_t ws = *r++;
        for (uint32_t e = 0u; e < 2u; e++) {
            uint32_t w = ws >> (4u * e) & 15u, at = 0u;
            w = w == 15u ? 16u : w;
            for (uint32_t j = 0u; j < 8u; j++, k++) {
                uint32_t z = 0u;
                for (uint32_t b = 0u; b < w; b++, at++) {
                    z |= (uint32_t)(r[at >> 3] >> (at & 7u) & 1u) << b;
                }
                uint16_t &c = was[o[fo + k] & 7u];
                c = (uint16_t)(c + (z >> 1 ^ (0u - (z & 1u))));
                memcpy(&o[88u + 2u * k], &c, 2);
            }
            r += w;
        }
    }
    s_bad += r != p + h[14];
    const uint32_t mg = 0x31534150u, fb = (uint32_t)o.size();
    memcpy(&o[0], &mg, 4);
    memcpy(&o[8], &fb, 4);
    return o;
}

uint32_t s_toCatch;
uint64_t s_sent, s_bytes;   /* on the wire, frames with samples */
void parse()   /* every sample of every frame */
{
    size_t at = 0u;
    while (s_got.size() - at >= 88u) {
        const uint8_t *p = &s_got[at];
        uint32_t h[9];
        memcpy(h, p, sizeof(h));
        uint32_t fb = h[2];
        const uint32_t cnt = h[6] & 0xFFFFu, wire = fb;
        const bool toCatch = Services::packRaw && cnt && h[0] == 0x31534150u && (h[1] >> 16) == 92u;   /* sent plain, the unit was behind */
        if ((h[0] != (Services::packRaw && cnt ? 0x315A4150u : 0x31534150u) && !toCatch) || (s_have && h[3] != s_seq + 1u)) {
            printf("frame order: magic %08x seq %u after %u\n", h[0], h[3], s_seq);
            s_untold++;
            s_got.clear();
            return;
        }
        if (s_got.size() - at < fb) {
            break;
        }
        s_seq  = h[3];
        s_have = true;
        std::vector<uint8_t> pl;
        if (h[0] == 0x315A4150u) {
            pl = plain(p);
            p  = pl.data();
            fb = (uint32_t)pl.size();
        } else if (toCatch) {   /* as the packed one unpacked, 4 bytes more in the header */
            pl.assign(p, p + 88);
            pl.insert(pl.end(), p + 92, p + fb);
            s_bad += h[2] != 92u + 3u * cnt + (h[6] >> 24 ? cnt / 2u : 0u);
            p  = pl.data();
            fb = (uint32_t)pl.size();
            s_toCatch++;
        }
        if (cnt != 0u) {
            s_bytes += wire;
            s_sent++;
            uint32_t bad = 0u;
            for (uint32_t k = 0; k < cnt; k++) {
                uint16_t c;
                memcpy(&c, p + 88u + k * 2u, 2);
                bad += c != code(h[5] + k) || p[88u + cnt * 2u + k] != (((h[5] + k) & 1u) ? 3u : 0u);
            }
            const uint32_t mask = h[6] >> 24;
            bad += fb != 88u + cnt * 3u + (mask ? cnt / 2u : 0u);
            for (uint32_t k = 0; mask == 0x0Fu && k < cnt / 2u; k++) {   /* SPI: tapFrame()'s port words */
                bad += p[88u + cnt * 3u + k] != (((h[5] + 2u * k) * 40503u >> 3) >> 11 & 15u);
            }
            s_lined += mask == 0x0Fu;
            s_bad += bad;
            s_untold += s_runNo == h[4] && h[5] - s_cur != h[7];   /* a gap the header does not tell */
            s_gaps += h[7];
            s_runNo = h[4];
            s_cur   = h[5] + cnt;
            s_frames++;
        }
        at += wire;
    }
    s_got.erase(s_got.begin(), s_got.begin() + (long)at);
}

void pcIn(const std::vector<uint8_t> &f)
{
    const uint8_t *t = &f[34];
    if (t[13] & 2u) {   /* SYN-ACK */
        s_next = be32(t + 4) + 1u;
        s_mySeq++;
        s_up = true;
        pcSend(0x10u);
        return;
    }
    const uint32_t seq = be32(t + 4), len = (uint32_t)(f[16] << 8 | f[17]) - 40u;
    if (len == 0u) {
        return;
    }
    const uint32_t off = seq - s_next;
    if ((int32_t)off > 0) {
        s_early[seq] = std::vector<uint8_t>(f.begin() + 54, f.begin() + 54 + (long)len);
        pcSend(0x10u);
        return;
    }
    if ((int32_t)(off + len) <= 0) {   /* had it */
        pcSend(0x10u);
        return;
    }
    s_got.insert(s_got.end(), f.begin() + 54 + (long)(0u - off), f.begin() + 54 + (long)len);
    s_next += off + len;
    const bool hole = !s_early.empty();
    for (auto it = s_early.find(s_next); it != s_early.end(); it = s_early.find(s_next)) {
        s_got.insert(s_got.end(), it->second.begin(), it->second.end());
        s_next += (uint32_t)it->second.size();
        s_early.erase(it);
    }
    for (auto it = s_early.begin(); it != s_early.end();) {
        it = (int32_t)(it->first - s_next) < 0 ? s_early.erase(it) : std::next(it);
    }
    parse();
    if (hole || ++s_pending >= 2u) {
        s_pending = 0u;
        s_ackAt   = 0u;
        pcSend(0x10u);
    } else {
        s_ackAt = us64() + kHold;
    }
}

void out(const uint8_t *f, uint16_t n, bool gone)
{
    if (n < 54u || f[12] != 8u || f[13] != 0u || f[23] != 6u) {
        return;
    }
    if (s_watching && n > 54u) {
        const uint32_t seq = be32(f + 38);
        if (s_resent.empty()) {
            s_watch = seq;
        }
        if (seq == s_watch) {
            s_resent.push_back(us64());
        }
    }
    if (!gone) {
        s_toPc.emplace(s_wireEnd + kAir, std::vector<uint8_t>(f, f + n));
    }
}

uint32_t s_midUs;
void step(uint32_t us)   /* one pass of the main loop, then us of time */
{
    for (int k = 0; k < (int)CFG_ETH_RX_BUFS && !s_toUnit.empty() && s_toUnit.begin()->first <= us64(); k++) {
        const std::vector<uint8_t> f = s_toUnit.begin()->second;
        s_toUnit.erase(s_toUnit.begin());
        if (!(s_inOff && (int32_t)(s_inTo - ::ms()) > 0)) {
            Net::input(&f[0], (uint16_t)f.size());
        }
    }
    sampleTask();
    s_simUs += s_midUs;   /* the rest of the pass, between reading the samples and sending them */
    Services::pump();   /* as v5f/App */
    Services::task();
    Net::task();
    if (s_loopMs != 0u) {
        us += s_loopMs * 1000u;
        s_loopMs = 0u;
    }
    const uint64_t end = s_simUs + us;
    while (!s_toPc.empty() && s_toPc.begin()->first <= kBase + end && kBase + end >= s_pcTo) {
        s_simUs = s_toPc.begin()->first > us64() ? s_toPc.begin()->first - kBase : s_simUs;
        const std::vector<uint8_t> f = s_toPc.begin()->second;
        s_toPc.erase(s_toPc.begin());
        pcIn(f);
    }
    s_simUs = end;
    if (s_ackAt != 0u && s_ackAt <= us64()) {
        s_ackAt   = 0u;
        s_pending = 0u;
        pcSend(0x10u, s_lateIdle);
    }
}
void run(uint32_t msN)
{
    for (const uint64_t end = s_simUs + msN * 1000ull; s_simUs < end;) {
        step(100u);
    }
}

uint32_t s_ringN = CFG_ETH_STREAM_TX;   /* port 5026's own size, or the smaller one /ws/stream has */
bool     s_ringOk;
void connect()
{
    static uint8_t s_ring[CFG_ETH_STREAM_TX];
    if (s_up) {
        pcSend(4u);   /* the port has one slot */
        run(5u);
    }
    s_ringOk = Net::setTx(0u, s_ring, s_ringN);
    s_toPc.clear();
    s_toUnit.clear();
    s_early.clear();
    s_got.clear();
    s_up = s_have = false;
    s_pending = s_lateIdle = 0u;
    s_ackAt = s_lateTo = 0u;
    s_port++;
    s_mySeq += 100000u;
    pcSend(2u);
    run(20u);
}

unsigned s_fails;
void check(const char *what, bool ok, const std::string &t)
{
    printf("%s  sim: %s  %s\n", ok ? "PASS" : "FAIL", what, t.c_str());
    fflush(stdout);
    s_fails += !ok;
}
std::string num(const char *f, unsigned a = 0u, unsigned b = 0u, unsigned c = 0u, unsigned d = 0u, unsigned e = 0u)
{
    char x[200];
    snprintf(x, sizeof(x), f, a, b, c, d, e);
    return x;
}

/* A rise of the output on the unit [V] 12-28: 6.6 ms a pass of the main loop for a tenth of a second, 4.1 ms of samples go out in one */
void slowUnit(bool pack)
{
    s_bad = s_untold = 0u;
    const uint32_t g = s_gaps, c = s_toCatch, f = s_frames;
    unsigned hit = 0u;
    for (unsigned k = 0u; k < 60u; k++) {
        const uint32_t was = s_gaps;
        for (unsigned j = 0u; j < 15u; j++) {
            s_midUs = 3400u;
            step(3200u);
        }
        s_midUs = 0u;
        run(150u);
        step(137u);
        hit += s_gaps != was;
    }
    check(num("a slow unit, 6.6 ms a pass for 0.1 s, ring %u KB", s_lentOn ? CFG_NET_LOAN / 1024u : s_ringN / 1024u).c_str(), (hit == 0u || !pack) && s_bad == 0u && s_untold == 0u,
          num("%u of 60 lost samples, %u in all, %u bad, %u frames of %u sent plain", hit, s_gaps - g, s_bad, s_toCatch - c, s_frames - f));
}

struct Count { unsigned hit, worst, bad, untold, dead; };   /* dead: no frame arrived */
/* n events of one kind, each 137 us later in the frame period than the one before */
Count events(const char *kind, unsigned arg, unsigned n)
{
    Count c{};
    s_bad = s_untold = 0u;
    for (unsigned k = 0u; k < n; k++) {
        const uint32_t g = s_gaps, was = s_frames;
        if (strcmp(kind, "late") == 0) {
            s_lateTo = us64() + arg * 1000u;
        } else {
            dropCmd(kind, arg);
        }
        run(200u + arg);
        step(137u);
        c.hit += s_gaps != g;
        c.dead += s_frames - was < 50u;
        c.worst = s_gaps - g > c.worst ? s_gaps - g : c.worst;
    }
    c.bad    = s_bad;
    c.untold = s_untold;
    return c;
}

int main(bool pack)
{
    Services::packRaw = s_rough = pack;
    s_simOn = true;
    s_lentMs = 0u;   /* no lent ring yet */
    Net::setStatic(kUnit, 0xFFFFFF00u);
    Net::link(true);
    run(50u);
    connect();
    check("connected", s_up && s_ringOk, "");
    (void)ScpiDev::acq(true);
    run(300u);
    check("300 ms with no loss", s_frames > 100u && s_gaps == 0u && s_bad == 0u && s_untold == 0u, num("%u frames, %u samples lost, %u bad", s_frames, s_gaps, s_bad));

    static const struct { const char *kind; unsigned n; } kEv[] = {
        {"mid", 1}, {"tail", 1}, {"tail", 2}, {"tail", 3}, {"pair", 1}, {"pair", 3}, {"burst", 2}, {"burst", 4}, {"burst", 6}, {"burst", 8},
        {"burst", 11}, {"bre", 1}, {"bre", 4}, {"bre", 8}, {"bre", 11}, {"out", 2}, {"out", 8}, {"in", 8}, {"loop", 8}};
    for (const uint32_t ring : {CFG_WEB_WS_TX, CFG_ETH_STREAM_TX})
    for (const auto &e : kEv) {
        if (s_ringN != ring) {
            s_ringN = ring;
            (void)ScpiDev::acq(false);
            connect();
            (void)ScpiDev::acq(true);
            run(300u);
        }
        const Count c = events(e.kind, e.n, 100u);
        check(num((std::string(e.kind) + " %u, ring %u KB").c_str(), e.n, ring / 1024u).c_str(), s_ringOk && c.hit == 0u && c.bad == 0u && c.untold == 0u && c.dead == 0u,
              num("%u of 100 lost samples, worst %u, %u bad, %u gaps not told", c.hit, c.worst, c.bad, c.untold));
    }
    {
        const Count c = events("late", 50u, 20u);   /* longer than the unit holds: some are lost, no more than that */
        check("every ACK 50 ms late, once", c.worst <= 12u * 2048u && c.bad == 0u && c.untold == 0u && c.dead == 0u, num("%u of 20 lost samples, worst %u, %u bad, %u gaps not told", c.hit, c.worst, c.bad, c.untold));
    }

    /* the lent ring: there all the time, then wanted back again and again */
    s_lentOn = true;
    run(300u);
    check("the lent ring is taken", s_lentUsed && s_lentN == 1u, "");
    /* damaged packets in groups and a busy PC [V] 26.746: one resend a round trip takes longer than the unit holds */
    static const struct { const char *kind; unsigned n; } kGroup[] = {{"sieve", 4}, {"sieve", 8}, {"sieve", 16}, {"burst", 16}, {"burst", 24}, {"bre", 16}};
    for (const unsigned turn : {200u, 1000u, 2000u, 3000u}) {
        s_turn = turn;
        run(200u);
        for (const auto &e : kGroup) {
            const Count c = events(e.kind, e.n, 50u);
            check(num((std::string(e.kind) + " %u, answers after %u us").c_str(), e.n, turn).c_str(), c.hit == 0u && c.bad == 0u && c.untold == 0u && c.dead == 0u,
                  num("%u of 50 lost samples, worst %u, %u bad, %u gaps not told", c.hit, c.worst, c.bad, c.untold));
        }
    }
    s_turn = 0u;
    run(200u);
    if (getenv("PA_SLOW_ONLY")) {
        slowUnit(pack);
        exit(s_fails != 0u);
    }
    for (const auto &e : kEv) {
        const Count c = events(e.kind, e.n, 100u);
        check(num((std::string(e.kind) + " %u, lent ring").c_str(), e.n).c_str(), c.hit == 0u && c.bad == 0u && c.untold == 0u && c.dead == 0u,
              num("%u of 100 lost samples, worst %u, %u bad, %u gaps not told", c.hit, c.worst, c.bad, c.untold));
    }
    slowUnit(pack);
    if (getenv("PA_SLOW_ONLY")) {
        exit(s_fails != 0u);
    }
    for (const unsigned msLate : {25u, 30u, 35u, 40u, 50u, 55u, 60u, 65u, 70u, 80u}) {
        const Count c = events("late", msLate, 100u);
        check(num("every ACK %u ms late, lent ring", msLate).c_str(), (c.hit == 0u || msLate > (pack ? 60u : 35u)) && c.bad == 0u && c.untold == 0u && c.dead == 0u,
              num("%u of 100 lost samples, worst %u, %u bad, %u gaps not told", c.hit, c.worst, c.bad, c.untold));
    }
    {
        s_bad = s_untold = 0u;
        const uint32_t g = s_gaps, n = s_lentN;
        for (s_lentMs = 7u; s_lentMs < 200u; s_lentMs += 13u) {
            run(1000u);
        }
        check("the ring wanted back again and again, no loss", s_gaps == g && s_bad == 0u && s_untold == 0u && s_lentN > n + 100u,
              num("%u times, %u samples lost, %u bad, %u gaps not told", s_lentN - n, s_gaps - g, s_bad, s_untold));
        s_lentMs      = 23u;
        const Count c = events("burst", 4u, 100u);
        check("the same with 4 segments lost at a time", c.bad == 0u && c.untold == 0u && c.dead == 0u,
              num("%u of 100 lost samples, worst %u, %u bad, %u gaps not told", c.hit, c.worst, c.bad, c.untold));
        s_lentMs = 0u;
        s_lentOn = false;
        run(100u);
        check("given back", !s_lentUsed, "");
    }

    /* the copy of a frame takes this long: old frames are overwritten under it */
    s_copyUs = pack ? 2200u : 1500u;   /* packed: 1.5 ms no longer reaches it, the frame is given up before the copy */
    const uint32_t late = Services::stats().why[2], g = s_gaps;
    const Count    o    = events("out", pack ? 62u : 25u, 50u);   /* longer than the unit holds by a little */
    s_copyUs = 0u;
    run(200u);
    check("samples overwritten during the copy never go out", o.bad == 0u && o.untold == 0u && o.dead == 0u && Services::stats().why[2] != late,
          num("%u bad samples, %u gaps not told, %u samples lost, %u frames counted late", o.bad, o.untold, s_gaps - g, Services::stats().why[2] - late));
    check("frames counted = the gaps in the headers", Services::stats().lost == s_gaps, num("%u, %u", Services::stats().lost, s_gaps));

    /* idle headers whose ACK comes 50 ms late: the measured round trip is long. The wait must not double from there. */
    (void)ScpiDev::acq(false);
    connect();
    s_lateIdle = 10000u;
    run(3000u);
    check("connected again", s_up && s_have, "");
    s_lateIdle = 0u;
    (void)ScpiDev::acq(true);
    run(4u);
    dropCmd("out", 1500u);
    s_resent.clear();
    s_watching = true;
    run(1500u);
    s_watching = false;
    s_bad = s_untold = 0u;
    uint64_t first = 0u, most = 0u;
    for (size_t k = 1u; k < s_resent.size(); k++) {
        const uint64_t d = s_resent[k] - s_resent[k - 1u];
        first = k == 1u ? d : first;
        most  = d > most ? d : most;
    }
    check("an ACK 50 ms late: the wait does not grow", s_resent.size() > 3u && most <= (first > 20000u ? first : 20000u) + 2000u,
          num("first wait %u us, longest %u us, %u sends in 1.5 s", (unsigned)first, (unsigned)most, (unsigned)s_resent.size()));
    run(300u);
    const uint32_t f0 = s_frames;
    run(300u);
    check("the stream goes on after it", s_frames - f0 > 100u && s_bad == 0u && s_untold == 0u, num("%u frames, %u bad, %u gaps not told", s_frames - f0, s_bad, s_untold));
    /* a loss soon after such a start, before enough round trips are measured */
    for (const unsigned d : {3u, 10u, 30u, 100u}) {
        (void)ScpiDev::acq(false);
        connect();
        s_lateIdle = 10000u;
        run(3000u);
        s_lateIdle = 0u;
        (void)ScpiDev::acq(true);
        run(d);
        const uint32_t g0 = s_gaps;
        dropCmd("tail", 1u);
        run(400u);
        printf("INFO  sim: idle, then the stream starts and %u ms later a segment is lost: %u samples lost\n", d, s_gaps - g0);
    }
    /* the logic lines go along: a frame is 1 KB longer, nothing else changes */
    for (const uint32_t ring : {CFG_WEB_WS_TX, CFG_ETH_STREAM_TX}) {
        s_ringN = ring;
        (void)ScpiDev::acq(false);
        connect();
        (void)ScpiDev::set(ScpiDev::Par::Logic, 1u);
        ScpiDev::setDigListen(1u);
        (void)ScpiDev::acq(true);
        run(300u);
        s_bad = s_untold = s_gaps = s_frames = s_lined = 0u;
        run(2000u);
        check(num("with logic lines, ring %u KB: 2 s", ring / 1024u).c_str(), s_ringOk && s_frames > 770u && s_lined == s_frames && s_gaps == 0u && s_bad == 0u && s_untold == 0u,
              num("%u frames, %u with lines, %u samples lost, %u bad", s_frames, s_lined, s_gaps, s_bad));
        for (size_t n = 0u; n < sizeof(kEv) / sizeof(kEv[0]); n += 3u) {   /* every third kind: all 19 passed on 12-23 */
            const auto    &e  = kEv[n];
            const uint32_t f1 = s_frames, l1 = s_lined;
            const Count    c = events(e.kind, e.n, 100u);
            check(num((std::string(e.kind) + " %u with logic lines, ring %u KB").c_str(), e.n, ring / 1024u).c_str(), c.hit == 0u && c.bad == 0u && c.untold == 0u && c.dead == 0u && s_frames - f1 == s_lined - l1,
                  num("%u of 100 lost samples, worst %u, %u bad, %u gaps not told", c.hit, c.worst, c.bad, c.untold));
        }
        s_copyUs = 1500u;   /* old lines are overwritten under the copy as old samples are */
        const Count o2 = events("out", pack ? 62u : 25u, 50u);
        s_copyUs = 0u;
        run(200u);
        check("lines overwritten during the copy never go out", o2.bad == 0u && o2.untold == 0u && o2.dead == 0u, num("%u bad, %u gaps not told", o2.bad, o2.untold));
        (void)ScpiDev::set(ScpiDev::Par::Logic, 0u);
    }
    printf("INFO  sim: %u bytes a frame at the end\n", (unsigned)(s_bytes / (s_sent ? s_sent : 1u)));
    printf("SIM %s\n", s_fails ? "FAIL" : "PASS");
    return s_fails ? 1 : 0;
}

/* "net_tap simstall": the PC stands still once, then everything must be as before it: nothing lost, nothing sent again (owner 12-28:
 * a third of the samples gone until the page was loaded again) */
int stall()
{
    s_simOn = true;
    s_lentMs = 0u;
    Net::setStatic(kUnit, 0xFFFFFF00u);
    Net::link(true);
    run(50u);
    for (const bool pack : {false, true})
    for (const uint32_t ring : {CFG_WEB_WS_TX, CFG_ETH_STREAM_TX})
    for (const unsigned turn : {0u, 500u, 2000u, 5000u, 10000u}) {
        unsigned hit = 0u, n = 0u;
        uint32_t lost = 0u, again = 0u, few = ~0u;
        for (const unsigned hold : {5u, 10u, 15u, 20u, 30u, 40u, 60u, 80u, 100u, 150u, 300u}) {
            Services::packRaw = s_rough = pack;
            s_ringN = ring;
            s_turn  = 0u;
            (void)ScpiDev::acq(false);
            connect();
            (void)ScpiDev::acq(true);
            run(200u);
            s_turn = turn;
            run(300u);
            s_pcTo = us64() + hold * 1000u;
            run(hold + 700u);
            const uint32_t g = s_gaps, f = s_frames, r = Net::stats().fast + Net::stats().rto;
            run(1000u);
            const uint32_t l = s_gaps - g, a = Net::stats().fast + Net::stats().rto - r, fr = s_frames - f;
            n++;
            hit  += l != 0u || a != 0u;
            lost  = l > lost ? l : lost;
            again = a > again ? a : again;
            few   = fr < few ? fr : few;
        }
        check(num("the PC stands still 5 to 300 ms, answers after %u us, ring %u KB, %u", turn, ring / 1024u, pack).c_str(), hit == 0u && few > 300u && s_bad == 0u && s_untold == 0u,
              num("%u of %u not clean 0.7 to 1.7 s later: up to %u samples lost, %u resends, %u frames at least", hit, n, lost, again, few));
    }
    printf("SIMSTALL %s\n", s_fails ? "FAIL" : "PASS");
    return s_fails ? 1 : 0;
}

/* The waiting line: the PC takes nothing for a while, every sample still comes */
int spill()
{
    s_simOn = true;
    s_lentMs = 0u;
    s_lentOn = true;
    Services::spareTest = getenv("PA_NOSPARE") == nullptr;   /* the page alone. PA_NOSPARE: with a program on port 5026 beside it */
    Net::setStatic(kUnit, 0xFFFFFF00u);
    Net::link(true);
    run(50u);
    const auto fresh = [](bool pack) {
        Services::packRaw = s_rough = pack;
        s_ringN = CFG_WEB_WS_TX;
        (void)ScpiDev::acq(false);
        run(300u);
        connect();
        (void)ScpiDev::acq(true);
        run(300u);
        if (getenv("PA_PH")) {   /* every case with the card's pauses at this place, 0 to 59 */
            s_spN = (uint32_t)atoi(getenv("PA_PH"));
        }
        s_bad = s_untold = 0u;
    };
    struct Case { const char *what; uint32_t slots, pause; unsigned away, n; bool loss; };
    static const Case kC[] = {
        {"RAM only", 0u, 0u, 60u, 30u, false},           {"RAM only", 0u, 0u, 100u, 30u, false},
        {"with the card", CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK, 48000u, 60u, 20u, false}, {"with the card", CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK, 48000u, 150u, 20u, false},
        {"with the card", CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK, 48000u, 400u, 12u, false}, {"with the card", CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK, 48000u, 1000u, 8u, false},
        {"with the card, long pauses", CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK, 81000u, 1000u, 8u, false},   /* 14 frames lost in 8 times up to 0.1.84. The real card paused so long once in 60 MB [V] 12-28 */
        {"longer than the card holds", 20u, 48000u, 1500u, 4u, true},
    };
    for (const bool pack : {true, false}) {
        for (const Case &c : kC) {
            fresh(pack);
            s_spOn = true;
            s_spSlots = c.slots;
            s_spPauseUs = c.pause;
            const uint32_t g = s_gaps, f = s_frames, w = Spill::stats().writes, r = Spill::stats().reads, b = Spill::stats().broken;
            const uint64_t t = s_simUs;
            for (unsigned k = 0u; k < c.n; k++) {
                s_pcTo = us64() + c.away * 1000u;
                run(c.away + 500u + 37u * k % 100u);
                step(137u);
            }
            run(2500u);
            const uint32_t all = (uint32_t)((s_simUs - t) * 8u / 10u / 2048u);
            check(num((std::string(c.what) + ", the PC away %u ms, %u").c_str(), c.away, pack).c_str(),
                  (s_gaps == g || c.loss || (!pack && c.away > 60u)) &&  s_bad == 0u && s_untold == 0u && Spill::waiting() == 0u && s_frames - f + (s_gaps - g) / 2048u + 8u >= all && Spill::stats().broken == b,
                  num("%u times, %u samples lost, %u bad", c.n, s_gaps - g, s_bad) + num(", %u untold, card %u written, %u read", s_untold, Spill::stats().writes - w, Spill::stats().reads - r));
        }
    }
    /* The card pauses in three commands in a row, 237 ms: longer than the RAM holds at 1.1 MB/s, so a loss is known then, the bytes still right */
    for (const unsigned away : {80u, 200u, 1000u, 3000u}) {
        fresh(true);
        s_spOn = true;
        s_spSlots = CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK;
        s_spPauseUs = 79000u;
        s_spRow = 3u;
        const uint32_t g = s_gaps;
        for (unsigned k = 0u; k < 10u; k++) {
            s_pcTo = us64() + away * 1000u;
            run(away + 1500u + 37u * k % 100u);
            step(137u);
        }
        run(2500u);
        check(num("three pauses in a row, the PC away %u ms", away).c_str(), (s_gaps == g || away > 500u) && s_bad == 0u && s_untold == 0u && Spill::waiting() == 0u, num("%u samples lost, %u bad, %u untold", s_gaps - g, s_bad, s_untold));
        s_spRow = 1u;
    }
    /* Packets lost on the way as well, and both sides of the line in use again and again */
    fresh(true);
    s_spSlots = CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK;
    s_spPauseUs = 48000u;
    {
        const uint32_t g = s_gaps;
        for (unsigned k = 0u; k < 60u; k++) {
            dropCmd("burst", 4u);
            s_pcTo = us64() + (k * 53u % 200u) * 1000u;
            run(120u + k * 29u % 150u);
        }
        s_pcTo = 0u;
        run(1500u);
        check("away and packets lost, no rest between", s_bad == 0u && s_untold == 0u && s_gaps == g && Spill::waiting() == 0u, num("%u samples lost, %u bad, %u untold", s_gaps - g, s_bad, s_untold));
    }
    /* A card that fails: what is in RAM still comes, a chunk that does not come back ends the stream, and the next one is right */
    static const struct { const char *what; uint32_t fail; bool ends; } kF[] = {{"writes fail", 1u, false}, {"reads fail", 2u, true}, {"other bytes come back", 4u, true}};
    for (const auto &x : kF) {
        fresh(true);
        s_spFail = x.fail;
        const uint32_t b = Spill::stats().broken;
        s_pcTo = us64() + 700000u;
        run(1200u);
        const uint32_t e = Spill::stats().broken - b;
        s_spFail = 0u;
        const uint32_t bad = s_bad;
        fresh(true);
        const uint32_t f = s_frames;
        s_pcTo = us64() + 400000u;
        run(1200u);
        check((std::string("the card: ") + x.what).c_str(), bad == 0u && s_bad == 0u && s_untold == 0u && (e != 0u) == x.ends && s_frames - f > 400u && Spill::waiting() == 0u,
              num("%u bad, stream ended %u times, %u frames from the next", bad + s_bad, e, s_frames - f));
    }
    /* The RAM is wanted back while it holds something: nothing new goes in, what waits goes out */
    fresh(true);
    s_pcTo = us64() + 80000u;
    run(70u);
    s_spOn = false;
    run(30u);
    run(500u);
    check("wanted back while in use", s_bad == 0u && s_untold == 0u && !s_spUsed, num("%u bad, %u untold", s_bad, s_untold));
    /* The connection goes while the card works */
    s_spOn = true;
    fresh(true);
    s_pcTo = us64() + 900000u;
    run(400u);
    fresh(true);
    run(1500u);
    check("a new stream while the card works", s_bad == 0u && s_untold == 0u && !s_spUsed, num("%u bad, %u untold", s_bad, s_untold));
    /* A rise with a busy PC that answers late: long passes while the send ring stays nearly full, room for a packed frame but not for two plain ones */
    for (const unsigned passUs : {5400u, 8000u, 10000u, 11000u}) {
        fresh(true);
        const uint32_t g = s_gaps;
        uint32_t hit = 0u;
        for (unsigned k = 0u; k < 45u; k++) {
            const uint32_t was = s_gaps;
            s_turn = 4000u + k * 1500u;
            run(150u);
            for (unsigned j = 0u; j < 25u; j++) {
                step(passUs);
            }
            s_turn = 0u;
            run(300u);
            hit += s_gaps != was;
        }
        check(num("25 passes of %u us, the PC answers after 4 to 70 ms", passUs).c_str(), s_gaps == g && s_bad == 0u && s_untold == 0u, num("%u of 45 lost, %u samples, %u bad, %u untold", hit, s_gaps - g, s_bad, s_untold));
    }
    printf("SIMSPILL %s\n", s_fails ? "FAIL" : "PASS");
    return s_fails ? 1 : 0;
}

/* "net_tap simcard [old|chance|place]": the waiting line on the card as measured (cardPause()). What is lost is counted, not judged: only wrong
 * or missing bytes fail. Every event has pauses of its own, the same ones for every version of the firmware */
int card(const char *only)
{
    s_simOn = true;
    s_lentMs = 0u;
    s_lentOn = true;
    Services::spareTest = getenv("PA_NOSPARE") == nullptr;   /* the page alone. PA_NOSPARE: with a program on port 5026 beside it */
    Net::setStatic(kUnit, 0xFFFFFF00u);
    Net::link(true);
    run(50u);
    s_spOn = true;
    s_spSlots = CFG_SPILL_SECTORS * 512u / CFG_SPILL_CHUNK;
    const unsigned times = getenv("PA_N") ? (unsigned)atoi(getenv("PA_N")) : 40u;
    static const struct { const char *name; Card c; uint32_t pct; } kM[] = {{"chance", Card::Chance, 30u}, {"place", Card::Place, 55u}};
    uint32_t sum = 0u;
    for (const auto &m : kM) {
        if (*only && strcmp(only, m.name) != 0) {
            continue;
        }
        s_card2 = m.c;
        for (const bool rises : {false, true})
        for (const unsigned away : {60u, 100u, 200u, 375u, 600u, 1000u}) {
            Services::packRaw = s_rough = true;
            s_rises = rises;
            s_ringN = CFG_WEB_WS_TX;
            s_pcTo = 0u;
            (void)ScpiDev::acq(false);
            run(300u);
            connect();
            (void)ScpiDev::acq(true);
            run(300u);
            s_bad = s_untold = 0u;
            const Spill::Stats a = Spill::stats();
            const uint32_t g = s_gaps;
            uint32_t hit = 0u, worst = 0u, slow = 0u;
            s_cardOps = s_cardPauses = s_cardJumps = 0u;
            for (unsigned k = 0u; k < times; k++) {
                s_cardRnd = 2654435761u * (k + 1u) ^ away << 8;
                for (unsigned j = 0u; j < 8u; j++) {
                    (void)cardRnd(2u);
                }
                s_cardPct = m.pct;
                const uint32_t was = s_gaps;
                const uint64_t t = s_simUs;
                s_turn = k % 4u * 500u;   /* a PC that was busy answers late for a while */
                s_pcTo = us64() + away * 1000u;
                run(away);
                while (Spill::waiting() != 0u && s_simUs - t < away * 1000u + 4000000u) {
                    run(5u);
                }
                slow = (uint32_t)(s_simUs - t) / 1000u - away > slow ? (uint32_t)(s_simUs - t) / 1000u - away : slow;
                s_turn = 0u;
                run(150u + 37u * k % 100u);
                step(137u);
                hit += s_gaps != was;
                worst = (s_gaps - was) / 2048u > worst ? (s_gaps - was) / 2048u : worst;
            }
            const Spill::Stats &b = Spill::stats();
            const uint32_t ops = b.ops - a.ops, pa = b.pauses - a.pauses;
            sum += (s_gaps - g) / 2048u;
            check(num((std::string(m.name) + (rises ? ", rises" : "") + ", away %u ms").c_str(), away).c_str(), s_bad == 0u && s_untold == 0u && b.broken == a.broken && Spill::waiting() == 0u,
                  num("%u of %u lost, %u frames, worst %u; empty after %u ms at most", hit, times, (s_gaps - g) / 2048u, worst, slow) +
                  num("; %u chunks, %u commands, %u%% paused, %u ms each; %u jumps", b.writes - a.writes, ops, ops ? pa * 100u / ops : 0u, pa ? (b.pauseMs - a.pauseMs) / pa : 0u, s_cardJumps) +
                  num("; last full: %u B, %u free, op %u, %u us", b.full.n != a.full.n ? b.full.waits : 0u, b.full.free, b.full.op, b.full.opUs));
        }
    }
    printf("SIMCARD %s, %u frames lost\n", s_fails ? "FAIL" : "PASS", sum);
    return s_fails ? 1 : 0;
}

}  // namespace Sim
