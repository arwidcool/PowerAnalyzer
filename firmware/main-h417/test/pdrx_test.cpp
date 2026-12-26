/* pdrx_test.cpp - board/PdSoftRx: made-up PD waveforms through a comparator, sampled as the board does it.
 * The bench charger's own message (26.974, 303 kbit/s, clean edges with glitches under 0.6 us) is one of them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <vector>

#include "../src/board/PdSoftRx.h"

namespace {

struct Rng {
    uint32_t s;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    double   u() { return (double)next() / 4294967296.0; }
};

const uint8_t kSym[16] = {0x1E, 0x09, 0x14, 0x15, 0x0A, 0x0B, 0x0E, 0x0F, 0x12, 0x13, 0x16, 0x17, 0x1A, 0x1B, 0x1C, 0x1D};
enum { S1 = 0x18, S2 = 0x11, S3 = 0x06, R1 = 0x07, R2 = 0x19, EOP = 0x0D };

struct Wave {
    std::vector<double> edges;   /* us, the line starts high (Rp) */
    double end = 0.0;            /* end of EOP */
};

struct Shape {
    double kbit = 303.0, jitter = 0.0, skew = 0.0, glitch = 0.0, drift = 0.0;   /* jitter us, skew us longer high, share of edges with a glitch */
};

void sym(std::vector<int> &b, int s) { for (int i = 0; i < 5; i++) b.push_back((s >> i) & 1); }

std::vector<int> bitsOf(const int (&set)[4], const uint8_t *d, size_t n, bool reset, bool badCrc = false)
{
    std::vector<int> b;
    for (int i = 0; i < 64; i++) b.push_back(i & 1);
    for (int k : set) sym(b, k);
    if (!reset) {
        std::vector<uint8_t> x(d, d + n);
        uint32_t c = PdSoftRx::crc(d, (uint32_t)n);
        if (badCrc) c ^= 0x100u;
        for (int i = 0; i < 4; i++) x.push_back((uint8_t)(c >> (8 * i)));
        for (uint8_t y : x) { sym(b, kSym[y & 15]); sym(b, kSym[y >> 4]); }
        sym(b, EOP);
    }
    return b;
}

Wave wave(const std::vector<int> &b, const Shape &s, Rng &r, double t0)
{
    Wave w;
    bool lv = true;
    double t = t0;
    const auto edge = [&](double at) {
        lv = !lv;
        double e = at + (lv ? -s.skew / 2 : s.skew / 2) + (r.u() - 0.5) * 2.0 * s.jitter;
        if (!w.edges.empty() && e <= w.edges.back()) e = w.edges.back() + 0.01;
        w.edges.push_back(e);
        if (r.u() < s.glitch) {   /* back and forth once more close to the edge */
            const double a = e + 0.05 + r.u() * 0.25, c = a + 0.05 + r.u() * 0.25;
            w.edges.push_back(a);
            w.edges.push_back(c);
        }
    };
    double ui = 1000.0 / s.kbit;
    for (int x : b) {
        edge(t);
        if (x) edge(t + ui / 2);
        t += ui;
        ui *= 1.0 + s.drift;
    }
    edge(t);             /* the last bit ends with an edge, then low for 1 us at least, then Rp */
    w.end = t;
    if (lv) { edge(t + ui / 2); t += ui / 2; }
    w.edges.push_back(t + 1.3);
    return w;
}

struct Rx {
    std::vector<std::vector<uint8_t>> frames;
    std::vector<double> at;      /* when the frame was handed over */
    int hard = 0, cable = 0;
};

/* the board's way: a ring, half after half */
Rx run(PdSoftRx &d, const Wave &w, double hz, double phase, double until, uint16_t other = 0xA0u)
{
    Rx out;
    size_t e = 0;
    bool lv = true;
    std::vector<uint16_t> half;
    const double dt = 1e6 / hz;
    for (double t = phase; t < until; t += dt) {
        while (e < w.edges.size() && w.edges[e] <= t) { lv = !lv; e++; }
        half.push_back((uint16_t)(other | (lv ? 1u : 0u)));
        if (half.size() == CFG_PDRX_RING / 2u) {
            uint32_t i = 0;
            while (i < half.size()) {
                i += d.feed(half.data() + i, (uint32_t)half.size() - i);
                if (d.got() == PdSoftRx::FRAME) { out.frames.emplace_back(d.buf(), d.buf() + d.len()); out.at.push_back(t); }
                if (d.got() == PdSoftRx::HARD) out.hard++;
                if (d.got() == PdSoftRx::CABLE) out.cable++;
            }
            half.clear();
        }
    }
    return out;
}

int g_fail;
void line(const char *t, bool good) { printf("%-72s %s\n", t, good ? "PASS" : "FAIL"); g_fail += !good; }

const int kSop[4] = {S1, S1, S1, S2};

double errorsAt(const Shape &s, uint32_t n, Rng &r, bool worst = false)
{
    uint32_t bad = 0;
    for (uint32_t k = 0; k < n; k++) {
        uint8_t m[30];
        const size_t len = 2u + 4u * (r.next() % 8u);
        for (uint8_t &x : m) x = (uint8_t)r.next();
        PdSoftRx d;
        const Wave w = wave(bitsOf(kSop, m, len, false), s, r, 20.0 + r.u() * 60.0);
        const Rx x = run(d, w, CFG_PDRX_HZ, r.u() * 0.4, w.end + 160.0);
        const bool good = x.frames.size() == 1u && x.frames[0].size() == len && memcmp(x.frames[0].data(), m, len) == 0;
        bad += !good;
        if (good && x.at[0] - w.end > 60.0) { bad++; if (worst) printf("  late: %.0f us\n", x.at[0] - w.end); }
    }
    return (double)bad / n;
}

}  // namespace

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    Rng r{4711u};
    {   /* CRC against the known check value, and the bench message */
        line("CRC-32 of 123456789", PdSoftRx::crc((const uint8_t *)"123456789", 9u) == 0xCBF43926u);
        const uint8_t m[18] = {0xA1, 0x43, 0x2C, 0x91, 0x01, 0x0A, 0x2C, 0xD1, 0x02, 0x00, 0x2C, 0xB1, 0x04, 0x00, 0x45, 0x41, 0x06, 0x00};
        Shape s;
        s.glitch = 0.05;
        bool good = true;
        for (int k = 0; k < 2000; k++) {
            PdSoftRx d;
            const Wave w = wave(bitsOf(kSop, m, sizeof(m), false), s, r, 30.0 + r.u() * 50.0);
            const Rx x = run(d, w, CFG_PDRX_HZ, r.u() * 0.4, w.end + 160.0);
            good = good && x.frames.size() == 1u && x.frames[0].size() == sizeof(m) && memcmp(x.frames[0].data(), m, sizeof(m)) == 0;
        }
        line("the bench charger's offer, 2000 times, glitches on 5 % of the edges", good);
    }
    struct C { const char *t; Shape s; double limit; } c[] = {
        {"303 kbit/s, clean", {303, 0, 0, 0, 0}, 0.0},
        {"270 kbit/s", {270, 0.05, 0, 0, 0}, 0.0},
        {"330 kbit/s", {330, 0.05, 0, 0, 0}, 0.0},
        {"edges 0.1 us to and fro", {303, 0.1, 0, 0, 0}, 0.0},
        {"270 kbit/s, edges 0.15 us to and fro", {270, 0.15, 0, 0, 0}, 0.0},
        {"330 kbit/s, edges 0.15 us to and fro", {330, 0.15, 0, 0, 0}, 0.001},
        {"high 0.25 us longer than low (3 A in the ground wire)", {303, 0.05, 0.25, 0, 0}, 0.0},
        {"low 0.25 us longer than high", {303, 0.05, -0.25, 0, 0}, 0.0},
        {"glitches up to 0.6 us after 2 % of the edges", {303, 0.03, 0, 0.02, 0}, 0.01},
        {"glitches up to 0.6 us after 10 % of the edges", {303, 0.03, 0, 0.10, 0}, 0.05},
    };
    for (const C &x : c) {
        const double e = errorsAt(x.s, 4000u, r, true);
        char t[120];
        snprintf(t, sizeof(t), "%s: %.2f %% lost", x.t, e * 100.0);
        line(t, e <= x.limit);
    }
    {   /* resets, cable words, bad CRC, noise */
        bool h = true, cb = true, k1 = true, cr = true, k3 = true;
        for (int k = 0; k < 1000; k++) {
            Shape s;
            s.jitter = 0.08;
            const int hr[4] = {R1, R1, R1, R2}, cbr[4] = {R1, S1, R1, S3}, s1[4] = {S1, S1, S3, S3}, one[4] = {S1, S1, S1, S1};
            const uint8_t m[2] = {0x61, 0x01};
            auto go = [&](const std::vector<int> &b) { PdSoftRx d; const Wave w = wave(b, s, r, 30.0 + r.u() * 50.0); return run(d, w, CFG_PDRX_HZ, r.u() * 0.4, w.end + 160.0); };
            Rx x = go(bitsOf(hr, nullptr, 0, true));
            h  = h && x.hard == 1 && x.frames.empty() && x.cable == 0;
            x  = go(bitsOf(cbr, nullptr, 0, true));
            cb = cb && x.cable == 1 && x.hard == 0;
            x  = go(bitsOf(s1, m, 2, false));
            k1 = k1 && x.frames.empty() && x.hard == 0;
            x  = go(bitsOf(kSop, m, 2, false, true));
            cr = cr && x.frames.empty();
            x  = go(bitsOf(one, m, 2, false));   /* one K-code of the four broken */
            k3 = k3 && x.frames.size() == 1u;
        }
        line("Hard Reset seen", h);
        line("Cable Reset told apart", cb);
        line("messages for the cable (SOP') left alone", k1);
        line("wrong CRC: nothing handed over", cr);
        line("3 of 4 start codes are enough", k3);
    }
    {   /* random edges: nothing may come out */
        PdSoftRx d;
        Wave w;
        double t = 10.0;
        for (int i = 0; i < 3000000; i++) { t += 0.2 + r.u() * 4.5; w.edges.push_back(t); }
        const Rx x = run(d, w, CFG_PDRX_HZ, 0.0, t);
        printf("  %.0f s of noise: %u frames, %d hard resets, %d cable resets\n", t * 1e-6, (unsigned)x.frames.size(), x.hard, x.cable);
        line("noise makes no message", x.frames.empty());
    }
    {   /* two messages close together: GoodCRC right behind, and a cut one before a good one */
        bool good = true;
        for (int k = 0; k < 1000; k++) {
            Shape s;
            const uint8_t a[2] = {0x61, 0x03}, b[2] = {0xA3, 0x05};
            Wave w = wave(bitsOf(kSop, a, 2, false), s, r, 30.0 + r.u() * 40.0);
            if (k & 1) w.edges.resize(w.edges.size() * 3 / 5 / 2 * 2);
            const Wave v = wave(bitsOf(kSop, b, 2, false), s, r, w.end + 25.0 + r.u() * 60.0);
            w.edges.insert(w.edges.end(), v.edges.begin(), v.edges.end());
            PdSoftRx d;
            const Rx x = run(d, w, CFG_PDRX_HZ, r.u() * 0.4, v.end + 160.0);
            good = good && x.frames.size() == ((k & 1) ? 1u : 2u) && x.frames.back()[0] == b[0];
        }
        line("25 us between two messages, and one cut off before a good one", good);
    }
    {   /* the other register bits change on the way */
        bool good = true;
        const uint8_t m[6] = {0x61, 0x13, 1, 2, 3, 4};
        for (int k = 0; k < 200; k++) {
            PdSoftRx d;
            const Wave w = wave(bitsOf(kSop, m, 6, false), Shape{}, r, 70.0);
            (void)run(d, Wave{}, CFG_PDRX_HZ, 0.0, 300.0, 0x40u);
            good = good && run(d, w, CFG_PDRX_HZ, r.u() * 0.4, w.end + 160.0, 0x80u).frames.size() == 1u;
        }
        line("threshold changed in between", good);
    }
    {   /* a sample request lost on the way to the DMA, 1 in 500 */
        uint32_t bad = 0;
        for (int k = 0; k < 4000; k++) {
            uint8_t m[18];
            for (uint8_t &x : m) x = (uint8_t)r.next();
            PdSoftRx d;
            const Wave w = wave(bitsOf(kSop, m, sizeof(m), false), Shape{}, r, 60.0);
            std::vector<uint16_t> s;
            size_t e = 0;
            bool lv = true;
            for (double t = r.u() * 0.3; t < w.end + 60.0; t += 1e6 / CFG_PDRX_HZ) {
                while (e < w.edges.size() && w.edges[e] <= t) { lv = !lv; e++; }
                if (r.next() % 500u != 0u) s.push_back((uint16_t)(0x82u | (lv ? 1u : 0u)));
            }
            uint32_t i = 0;
            bool got = false;
            while (i < s.size()) { i += d.feed(s.data() + i, (uint32_t)s.size() - i); got = got || (d.got() == PdSoftRx::FRAME && memcmp(d.buf(), m, sizeof(m)) == 0); }
            bad += !got;
        }
        printf("  one sample in 500 missing: %u of 4000 messages lost\n", bad);
        line("missing samples", bad <= 4u);
    }
    printf("%s\n", g_fail ? "FAIL" : "ALL PASS");
    return g_fail != 0;
}
