/* recharge_test: board/Recharge.h against the rule it replaces (SoftRange::loadOver), as RangeCmp::softPair runs both.
 *   recharge_test                                  the table and made-up changes
 *   recharge_test <raw.bin> <limit mA> [...]       every change LOW to MID of raw records, as recorded and with loads put on top */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "board/Recharge.h"
#include "board/SoftRange.h"

static int fails = 0;
#define CK(c, ...) do { if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct S { uint32_t us, first; uint16_t code; uint8_t ch; };   /* a good current sample as the window's DMA takes it: every second frame, the even ones.
                                                                * first: when MID's first reading of this stay was, even or odd */
static const uint32_t kData = 3u;   /* us from a sample to its interrupt, at least 2: the time runs early by this */

/* The pair at which each rule says HIGH, -1 never. m: MID's samples from the first on, load codes on top from its sample 'from' on */
static const uint16_t kWide = (uint16_t)(1313 + (int64_t)CFG_FINE_MID_WIDE_NA * 1048576 / 1000000000);   /* the trip while the recharge runs, in hardware */
struct Said { int was, now; bool ends, trip; double most; };
static Said judge(const std::vector<S> &m, uint32_t t0, uint32_t low, uint32_t phase, uint16_t lim, uint32_t load, uint32_t from)
{
    Said       r = {-1, -1, false, false, -1e9};
    const auto at = [&](size_t k) { const uint32_t c = m[k].code + (k >= from ? load : 0u); return (uint16_t)(c > 65535u ? 65535u : c); };
    for (size_t k = phase; k < m.size() && (r.was < 0 || r.now < 0); k += 2) {
        const uint16_t b = at(k), a = k == 0u ? (uint16_t)0u : at(k - 1u);
        if (b <= lim) {
            r.ends = true;   /* the trip has the limit from here on */
            break;
        }
        if (b > kWide || a > kWide) {   /* both the same */
            r.trip = true;
            r.was  = r.was < 0 ? (int)k : r.was;
            r.now  = r.now < 0 ? (int)k : r.now;
            break;
        }
        const uint32_t us = m[k].us - t0 + kData, off = Recharge::codes(low, us);
        r.most = (double)b - off > r.most ? (double)b - off : r.most;
        if (r.was < 0 && a != 0u && SoftRange::loadOver(a, b, lim)) {
            r.was = (int)k;
        }
        if (r.now < 0 && a != 0u && SoftRange::loadOver(a, b, lim) && b > lim + off) {
            r.now = (int)k;
        }
    }
    return r;
}

template <class T> static T get(const uint8_t *p) { T v; memcpy(&v, p, sizeof(v)); return v; }

static void record(const char *name, double limMa)
{
    FILE *f = fopen(name, "rb");
    if (f == nullptr) { CK(false, "cannot open %s", name); return; }
    std::vector<S> c;
    std::vector<uint8_t> b(65536);
    uint32_t t = 0u, since = 0u, was = 9u, volts[2] = {};
    while (fread(b.data(), 1, 64, f) == 64 && memcmp(b.data(), "PAS1", 4) == 0) {
        const uint32_t fb = get<uint32_t>(&b[8]), n = get<uint16_t>(&b[24]);
        if (fb < 64u || fb > 65536u || fread(&b[64], 1, fb - 64u, f) != fb - 64u) { break; }
        if (n == 0u) { continue; }
        t += get<uint32_t>(&b[28]) * 2u;
        const uint8_t *cd = &b[get<uint32_t>(&b[52])], *fl = &b[get<uint32_t>(&b[56])];
        for (uint32_t k = 0u; k < n; k++) {
            t += ((fl[k] >> 5) & 6u) | ((fl[k] >> 3) & 1u);
            const uint32_t ch = fl[k] & 7u, odd = (get<uint32_t>(&b[20]) + k) & 1u;
            if ((fl[k] & 0x30u) == 0u) {
                volts[odd] += ch == 3u;
                if (ch < 3u) {
                    since = ch != was ? t : since;
                    was   = ch;
                    if (odd == 0u) { c.push_back({t, since, get<uint16_t>(cd + 2 * k), (uint8_t)ch}); }
                }
            }
            t++;
        }
    }
    fclose(f);
    CK(volts[0] == 0u, "a voltage in an even frame: %u", volts[0]);
    const uint16_t lim = (uint16_t)(1313.0 + limMa * 1048.576);
    uint32_t all = 0u, unknown = 0u, wasHigh = 0u, nowHigh = 0u, gapLo = ~0u, gapHi = 0u, loads = 0u, later = 0u, missed = 0u, laterMost = 0u, small = 0u, smallWas = 0u, smallNow = 0u, sooner = 0u;
    double   most = -1e9, mostAt = 0;
    static const double kOver[] = {1.0, 2.0, 5.0, 15.0, 40.0}, kUnder[] = {0.25, 0.5, 0.75};
    for (size_t k = 40; k + 200 < c.size(); k++) {
        if (c[k - 1].ch != 0u || c[k].ch != 1u || c[k].us - c[k - 1].us > 60u) { continue; }
        std::vector<S> m;
        const uint32_t t0 = c[k].first;
        for (size_t i = k; i < k + 40 && c[i].ch == 1u; i++) { m.push_back(c[i]); }
        if (m.size() < 12u) { continue; }
        all++;
        const uint32_t gap = c[k].us - c[k - 1].us;
        gapLo = gap < gapLo ? gap : gapLo;
        gapHi = gap > gapHi ? gap : gapHi;
        for (uint32_t ph = 0u; ph < 2u; ph++) {   /* where the pairs lie is not in the record: both */
            const uint32_t p1 = (c[k - 1 - ph].code + c[k - 2 - ph].code) / 2u, p2 = (c[k - 3 - ph].code + c[k - 4 - ph].code) / 2u;
            const uint32_t low = p1 < p2 ? p1 : p2;
            unknown += low < Recharge::kZero;
            const Said r = judge(m, t0, low, ph, lim, 0u, 0u);
            wasHigh += r.was >= 0;
            nowHigh += r.now >= 0;
            if (r.most > most) { most = r.most; mostAt = c[k].us * 1e-6; }
            for (uint32_t from = 0u; from < 24u; from += 3u) {
                for (double d : kOver) {   /* a load over the limit, by itself */
                    const Said q = judge(m, t0, low, ph, lim, (uint32_t)((limMa + d) * 1048.576), from);
                    loads++;
                    if (q.ends) { loads--; continue; }   /* under the limit before it came: the trip's */
                    missed += q.now < 0 && q.was >= 0;
                    const bool l = q.now >= 0 && q.was >= 0 && q.now > q.was;
                    later += l;
                    sooner += q.now >= 0 && (q.was < 0 || q.now < q.was);
                    if ((l || (q.now < 0 && q.was >= 0)) && getenv("LIST") != nullptr) {
                        printf("   %.6f s phase %u from %u load %.1f mA low %u (%u %u %u %u): was %d now %d |", c[k].us * 1e-6, ph, from, limMa + d, low, c[k - 4].code, c[k - 3].code, c[k - 2].code, c[k - 1].code, q.was, q.now);
                        for (size_t i = ph; i < m.size() && i < 24u; i += 2) { printf(" %.1f-%.1f", (m[i].code - 1313) / 1048.576, Recharge::codes(low, m[i].us - t0 + kData) / 1048.576); }
                        printf("\n");
                    }
                    laterMost = l && (uint32_t)(q.now - q.was) > laterMost ? (uint32_t)(q.now - q.was) : laterMost;
                }
                for (double d : kUnder) {   /* one that fits MID */
                    const Said q = judge(m, t0, low, ph, lim, (uint32_t)(limMa * d * 1048.576), from);
                    small++;
                    smallWas += q.was >= 0;
                    smallNow += q.now >= 0;
                }
            }
        }
    }
    CK(later == 0u && missed == 0u, "a load over the limit is held back");
    CK(nowHigh <= wasHigh && smallNow <= smallWas, "more changes to HIGH than before");
    const char *n = strrchr(name, '/');
    printf("%s, limit %.1f mA: %u changes (x 2), LOW not known %u, pause %u to %u us\n", n ? n + 1 : name, limMa, all, unknown, gapLo, gapHi);
    printf("  as recorded: HIGH by the old rule %u, by the new %u. Largest load seen %.2f mA at %.6f s\n", wasHigh, nowHigh, (most - 1313.0) / 1048.576, mostAt);
    printf("  load over the limit put on top, %u: sooner %u, later %u (by %u samples at most), missed %u\n", loads, sooner, later, laterMost, missed);
    printf("  load that fits MID put on top, %u: to HIGH for nothing, old %u, new %u\n", small, smallWas, smallNow);
}

int main(int argc, char **argv)
{
    for (uint32_t us = 0u; us < 80u; us++) {
        for (uint32_t low = 1313u; low < 65535u; low += 97u) {
            CK(Recharge::codes(low, us) >= Recharge::codes(low, us + 1u), "grows with time: %u us", us);
            CK(low + 97u > Recharge::kEnd || Recharge::codes(low + 97u, us) >= Recharge::codes(low, us), "falls with LOW: %u", low);
            CK(Recharge::codes(low, us) < 45000u, "over full scale");
        }
        CK(Recharge::codes(0u, us) == 0u && Recharge::codes(1312u, us) == 0u, "LOW not known");
    }
    for (int k = 1; k + 1 < argc; k += 2) {
        record(argv[k], atof(argv[k + 1]));
    }
    printf(fails ? "%d FAILED\n" : "recharge_test: all pass\n", fails);
    return fails != 0;
}
