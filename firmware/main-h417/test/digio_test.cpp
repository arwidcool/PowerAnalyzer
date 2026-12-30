/* digio_test: the logic port as a bus, without the chip (board/DigMath.h). Dividers never faster than asked. The UART's receive queue
 * against a plain list, any traffic and any pause between two looks. The I2C steps on a model of the block: a target that answers,
 * refuses or is not there, 1 to 264 bytes each way, the main loop late at random: every byte and every bus event is right. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <deque>
#include <string>
#include <vector>
#include "board/DigMath.h"
using namespace DigMath;
static int fails = 0;
static unsigned long checks = 0;
#define CK(c, ...) do { checks++; if (!(c) && fails++ < 20) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static uint32_t rnd() { static uint32_t x = 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }

static void clocks()
{
    for (uint32_t b = 3100u; b <= 12500000u; b += 1u + b / 400u) {
        const uint32_t d = uartDiv(b), r = uartReal(d);
        CK(d >= 16u && d <= 65535u, "baud %u div %u", b, d);
        CK((r > b ? r - b : b - r) * 1000ull <= (b > 1000000u ? (unsigned long long)b * 1000u / (2u * d) + 1000u : b * 5ull), "baud %u gives %u", b, r);
    }
    for (uint32_t h = 781250u; h <= 50000000u; h += 1u + h / 300u) {
        const SpiClock k = spiClock(h);
        CK(k.br <= 7u && k.real <= h && spiClock(k.real).real == k.real && k.real == (k.fast ? (CFG_HCLK_HZ + k.br + 1u) / (k.br + 2u) : spiReal(k.br)), "spi %u gives %u", h, k.real);
        CK(!k.fast || k.br == 0u || CFG_HCLK_HZ / (k.br + 1u) > h, "spi %u: faster was possible", h);
        CK(k.fast == (h * 8ull >= CFG_HCLK_HZ), "spi %u: fast read", h);
        const uint8_t n = spiBr(h);
        CK(n <= 7u && spiReal(n) <= h, "spi %u gives %u", h, spiReal(n));
        CK(n == 0u || spiReal((uint8_t)(n - 1u)) > h, "spi %u: %u was possible", h, spiReal((uint8_t)(n - 1u)));
    }
    for (uint32_t h = 10000u; h <= 1000000u; h += 1u + h / 500u) {
        const I2cClock c = i2cClock(h, 0x8000u, 0x4000u, 60u);
        const uint32_t ccr = c.ckcfgr & 0x0FFFu, per = !(c.ckcfgr & 0x8000u) ? 2u : c.ckcfgr & 0x4000u ? 25u : 3u;
        CK(ccr >= 1u && (CFG_HCLK_HZ + per * ccr - 1u) / (per * ccr) == c.real && (h > 100000u && c.real <= 100000u ? true : i2cClock(c.real, 0x8000u, 0x4000u, 60u).real == c.real), "i2c %u ccr %u", h, ccr);
        CK(c.real <= h && c.real * 100ull >= h * 97ull, "i2c %u gives %u", h, c.real);
        CK((h > 100000u) == ((c.ckcfgr & 0xC000u) == 0x8000u), "i2c %u mode", h);
        CK(c.rtr >= 1u && c.rtr <= 63u, "i2c rise %u", c.rtr);
    }
}

static void queue()
{
    static uint32_t words[Queue::kQueue / 4u];
    static uint8_t  ring[Queue::kRing];
    for (int run = 0; run < 300; run++) {
        Queue q{words, 0, 0, 0, 0};
        q.clear();
        q.in = q.out = rnd() & ~3u;   /* the counts wrap */
        std::deque<uint8_t> want;
        uint32_t wr = 0u, sent = 0u, got = 0u, lost = 0u;
        bool     h = false, e = false;
        const bool lap = run % 3 == 2;
        for (int turn = 0; turn < 400; turn++) {
            uint32_t n = lap && rnd() % 20u == 0u ? 1024u + rnd() % 500u : rnd() % (rnd() % 4u ? 60u : 1024u);
            const uint32_t all = n;
            std::vector<uint8_t> now;
            while (n--) {
                const uint8_t b = (uint8_t)rnd();
                ring[wr] = b;
                now.push_back(b);
                wr = (wr + 1u) & (Queue::kRing - 1u);
                h = h || wr == Queue::kRing / 2u;
                e = e || wr == 0u;
            }
            sent += all;
            q.drain(ring, wr, h, e, 0xFFu);
            h = e = false;
            const size_t cut = all >= Queue::kRing ? all - (all - Queue::kRing) : 0u;   /* once round: only what is newer than one turn is there */
            for (size_t k = cut; k < now.size(); k++) {
                want.push_back(now[k]);
            }
            lost += (uint32_t)cut;
            while (want.size() > Queue::kQueue) {
                want.pop_front();
                lost++;
            }
            uint8_t        d[256];
            const uint16_t m = rnd() % 3u ? q.take(d, (uint16_t)(1u + rnd() % 256u)) : (uint16_t)0u;
            for (uint16_t k = 0; k < m; k++) {
                CK(!want.empty() && want.front() == d[k], "run %d turn %d byte %u", run, turn, k);
                if (!want.empty()) {
                    want.pop_front();
                }
            }
            got += m;
            CK(q.held() == want.size(), "run %d turn %d: %u held, %u wanted", run, turn, q.held(), (unsigned)want.size());
            CK(q.lost == lost, "run %d turn %d: lost %u, wanted %u", run, turn, q.lost, lost);
        }
        CK(sent == got + lost + q.held(), "run %d: %u sent, %u got, %u lost, %u held", run, sent, got, lost, q.held());
    }
}

/* ---------------------------------------------------------------- the I2C block, RM 21.6 */
struct Block;
struct Reg {
    uint16_t v = 0u;
    Block   *b = nullptr;
    int      id = 0;
    operator uint16_t();
    Reg &operator=(uint16_t x);
};
struct Block {
    Reg CTLR1, CTLR2, STAR1, STAR2, DATAR;
    std::string log;                 /* S address data P as they are on the bus */
    std::vector<uint8_t> in, out;    /* written to, read from the target */
    int  there = 1, refuseAt = -1;   /* target: answers its address; refuses byte n */
    bool rd = false, late = false, held = false, going = false, sr1Read = false;
    int  want = 0, bug = 0;
    uint8_t *dma = nullptr;
    int  left = 0, dir = 0;          /* 1 tx, 2 rx */
    Block() { Reg *r[5] = {&CTLR1, &CTLR2, &STAR1, &STAR2, &DATAR}; for (int i = 0; i < 5; i++) { r[i]->b = this; r[i]->id = i; } }
    void say(const char *f, unsigned x = 0) { char t[16]; snprintf(t, sizeof t, f, x); log += t; }
    void ctl(uint16_t x)
    {
        CTLR1.v = x;
        if ((x & kStop) && dir == 2 && going && left > 0) {
            late = true;   /* the byte on its way is finished first (RM CTLR1 STOP, master: after the current byte) */
            CTLR1.v = (uint16_t)(CTLR1.v & ~kStop);
        } else if (x & kStop) {
            say("P");
            CTLR1.v = (uint16_t)(CTLR1.v & ~kStop);
            STAR1.v = (uint16_t)(STAR1.v & ~(kBtf | kSb));
            going = false;
        }
        if (x & kStart) {
            CTLR1.v = (uint16_t)(CTLR1.v & ~kStart);
            if (going && dir == 2 && left > 0) { bug++; }
            say("S");
            STAR1.v = (uint16_t)((STAR1.v | kSb) & ~kBtf);
            going = false;
        }
    }
    void address(uint16_t x)
    {
        if (!(STAR1.v & kSb)) { bug++; return; }
        STAR1.v = (uint16_t)(STAR1.v & ~kSb);
        rd = x & 1u;
        say(rd ? "r%02X" : "w%02X", x >> 1);
        if (there) { STAR1.v = (uint16_t)(STAR1.v | kAddr); } else { STAR1.v = (uint16_t)(STAR1.v | kAf); }
    }
    void clearAddr()
    {
        if (!(STAR1.v & kAddr)) { return; }
        STAR1.v = (uint16_t)(STAR1.v & ~kAddr);
        going = true;
        if (rd && dir != 2) { bug++; }        /* the bytes would be lost */
        if (!rd && in.size() < 1000u && dir == 0) { }
    }
    /* some bus time goes by: up to n bytes */
    void run(int n)
    {
        while (n-- && going && dir && left) {
            if (dir == 1 && !rd) {
                const uint8_t d = *dma++;
                left--;
                say(".%02X", d);
                if ((int)in.size() == refuseAt) { STAR1.v = (uint16_t)(STAR1.v | kAf); going = false; return; }
                in.push_back(d);
                if (left == 0) { STAR1.v = (uint16_t)(STAR1.v | kBtf); }
            } else if (dir == 2 && rd) {
                const uint8_t d = (uint8_t)(out.size() * 37u + 5u);
                out.push_back(d);
                *dma++ = d;
                left--;
                const bool ack = (CTLR1.v & kAck) && !(left == 0 && (CTLR2.v & kLast));
                say(ack ? "+%02X" : "-%02X", d);
                if (!ack || late) { going = false; }
                if (late) { say("P"); late = false; }
            } else { bug++; return; }
        }
    }
};
Reg::operator uint16_t()
{
    if (id == 2) { b->sr1Read = true; }
    if (id == 3) { if (b->sr1Read) { b->clearAddr(); } b->sr1Read = false; }
    return v;
}
Reg &Reg::operator=(uint16_t x)
{
    if (id == 0) { b->ctl(x); } else if (id == 2) { v = (uint16_t)(v & (x | ~kErrs)); } else if (id == 4) { b->address(x); } else { v = x; }
    return *this;
}
struct Dma {
    Block &b;
    uint8_t tb[264], rb[264];
    void tx(uint16_t n) { b.dma = tb; b.left = n; b.dir = 1; }
    void rx(uint16_t n) { b.dma = rb; b.left = n; b.dir = 2; }
    uint32_t left() const { return (uint32_t)b.left; }
    void stop() { b.dir = 0; b.left = 0; }
};

/* one and two and a half rings between two looks: with the time for it the loss is said, never without */
static void laps()
{
    static uint32_t words[Queue::kQueue / 4u];
    static uint8_t  ring[Queue::kRing];
    for (uint32_t n = 1u; n <= 2600u; n++) {
        Queue q{words, 0, 0, 0, 0};
        const uint32_t from = rnd() % Queue::kRing;
        q.rd = from;
        bool h = false, e = false;
        for (uint32_t k = 1u; k <= n; k++) {
            h = h || (from + k) % Queue::kRing == Queue::kRing / 2u;
            e = e || (from + k) % Queue::kRing == 0u;
        }
        q.drain(ring, (from + n) % Queue::kRing, h, e, 0xFFu, n >= Queue::kRing * 3u / 2u);
        CK((q.lost != 0u) == (n >= Queue::kRing), "%u bytes at once: %u lost", n, q.lost);
    }
}

static void i2c()
{
    for (int run = 0; run < 60000; run++) {
        Block b;
        Dma   d{b, {}, {}};
        I2cJob<Block, Dma> j{};
        const uint8_t kind = (uint8_t)(rnd() % 4u), addr = (uint8_t)(rnd() % 128u);   /* write, read, both, only the address */
        const uint16_t nw = kind == 0u || kind == 2u ? (uint16_t)(1u + rnd() % 264u) : (uint16_t)0u, nr = kind == 1u || kind == 2u ? (uint16_t)(rnd() % 3u ? 1u + rnd() % 264u : 1u) : (uint16_t)0u;
        b.there    = rnd() % 8u != 0u;
        b.refuseAt = nw != 0u && rnd() % 8u == 0u ? (int)(rnd() % nw) : -1;
        for (uint16_t k = 0; k < 264u; k++) { d.tb[k] = (uint8_t)rnd(); }
        j.begin(b, addr, nw, nr);
        I2cEnd e = I2cEnd::Runs;
        int turns = 0;
        for (; e == I2cEnd::Runs && turns < 5000; turns++) {
            b.run((int)(rnd() % 3u ? rnd() % 4u : 200u));
            e = j.step(b, d);
        }
        std::string w = "S";
        char        t[8];
        const I2cEnd want = !b.there ? I2cEnd::NoAnswer : b.refuseAt >= 0 ? I2cEnd::Refused : I2cEnd::Ok;
        snprintf(t, sizeof t, nw || !nr ? "w%02X" : "r%02X", addr);
        w += t;
        if (b.there) {
            for (int k = 0; k < nw && !(b.refuseAt >= 0 && k > b.refuseAt); k++) { snprintf(t, sizeof t, ".%02X", d.tb[k]); w += t; }
            if (nw && nr && b.refuseAt < 0) { snprintf(t, sizeof t, "Sr%02X", addr); w += t; }
        }
        std::string got = b.log;
        if (b.there && b.refuseAt < 0 && nr) {
            for (int k = 0; k < nr; k++) { snprintf(t, sizeof t, k + 1 == nr ? "-%02X" : "+%02X", (uint8_t)(k * 37 + 5)); w += t; }
            CK((int)b.out.size() == nr && !b.late && memcmp(d.rb, b.out.data(), nr) == 0, "run %d: bytes read", run);
        }
        w += "P";
        CK(e == want, "run %d kind %u: end %d, wanted %d", run, kind, (int)e, (int)want);
        CK(got == w, "run %d: bus %s\n     wanted %s", run, got.c_str(), w.c_str());
        CK(b.bug == 0, "run %d: %d wrong steps", run, b.bug);
        CK((b.STAR1.v & kErrs) == 0u && b.dir == 0, "run %d: left clean", run);
    }
}

int main()
{
    clocks();
    queue();
    laps();
    i2c();
    printf("digio_test: %lu checks, %d failed\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
