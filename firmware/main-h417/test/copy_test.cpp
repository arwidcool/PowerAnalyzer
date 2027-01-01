/* copy_test.cpp - fastcopy.h = memcpy for every offset and length, nothing written outside; board/SamplePairs.h = one sample at a time. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "board/ProtectLogic.h"
#include "board/SamplePairs.h"
#include "board/SlotOrder.h"
#include "fastcopy.h"

namespace {
uint32_t s_r = 1u, s_twos;   /* s_twos: runs that held a pair of two current samples */
uint32_t rnd() { s_r ^= s_r << 13; s_r ^= s_r >> 17; s_r ^= s_r << 5; return s_r; }

int copies()
{
    alignas(4) static uint8_t src[2100], a[2100], b[2100];
    for (uint8_t &v : src) {
        v = (uint8_t)rnd();
    }
    for (uint32_t d = 0; d < 4u; d++) {
        for (uint32_t s = 0; s < 4u; s++) {
            for (uint32_t n = 0; n <= 2048u; n++) {
                memset(a, 0xA5, sizeof(a));
                memset(b, 0xA5, sizeof(b));
                FastCopy::copy(a + 8u + d, src + 8u + s, n);
                memcpy(b + 8u + d, src + 8u + s, n);
                if (memcmp(a, b, sizeof(a)) != 0) {
                    printf("copy_test FAIL: to +%u from +%u, %u bytes\n", d, s, n);
                    return 1;
                }
            }
        }
    }
    return 0;
}

int pairs()
{
    alignas(4) static uint16_t tx[1024], rx[1024];
    alignas(4) static uint8_t  fl[1024];
    for (uint32_t c = 0; c < 65536u; c++) {
        if (SamplePairs::uvOf(c) != (uint32_t)(((uint64_t)c * CFG_VREF_UV) >> CFG_ADC_BITS)) {
            printf("copy_test FAIL: uvOf %u\n", c);
            return 1;
        }
    }
    for (uint32_t k = 0; k < 20000u; k++) {
        const uint32_t n = 1u + rnd() % SamplePairs::kMost;
        const uint16_t wi = 0x2222u, wv = 0x3333u;
        const uint32_t base = rnd() & 0xFFFFu, span = 1u + rnd() % (k % 4u == 0u ? 65536u : 300u);
        for (uint32_t i = 0; i < 1024u; i++) {
            tx[i] = (i & 1u) != 0u && (k % 5u == 0u || (SlotOrder::kVolt >> (i / 2u + k) % SlotOrder::kPairs & 1u) != 0u) ? wv : wi;
            const uint32_t v = base + rnd() % span;
            rx[i] = (uint16_t)(v > 65535u ? 65535u : v);
            fl[i] = 0xEEu;
        }
        if (rnd() % 3u == 0u) {
            tx[rnd() % 1024u] ^= 0x200u;
        }
        SamplePairs::Work w{};
        w.tx = tx; w.rx = rx; w.flags = fl;
        w.words = (uint32_t)wv << 16 | wi;
        w.both  = (uint32_t)wi << 16 | wi;
        w.tags  = 0x0301u;
        w.low   = (rnd() & 1u) != 0u;
        w.i.ref = (uint16_t)rnd(); w.i.mn = w.i.mx = (uint16_t)rnd();
        w.v.ref = (uint16_t)rnd(); w.v.mn = w.v.mx = (uint16_t)rnd();
        w.prev = (uint16_t)rnd(); w.high = (uint16_t)rnd();
        SamplePairs::Work o = w;
        const uint32_t    got = SamplePairs::run(w, n);
        int64_t           is = 0, vs = 0, cur = 0;
        uint64_t          is2 = 0u, vs2 = 0u;
        uint32_t          m = 0u, nv = 0u;
        bool              twos = false;
        for (; m < n; m++) {
            const uint16_t c = rx[2u * m], v = rx[2u * m + 1u];
            const bool two = tx[2u * m + 1u] == wi;
            if (tx[2u * m] != wi || (!two && tx[2u * m + 1u] != wv) || c >= CFG_ACQ_SAT_CODE || (two && v >= CFG_ACQ_SAT_CODE)) {
                break;
            }
            nv += two ? 0u : 1u;
            twos = two || twos;
            const int64_t di = (int64_t)c - o.i.ref, dv = (int64_t)v - o.v.ref;
            is += di; is2 += (uint64_t)(di * di);
            o.i.mn = c < o.i.mn ? c : o.i.mn; o.i.mx = c > o.i.mx ? c : o.i.mx;
            if (two) {   /* the second half is a current sample too */
                const int64_t d2 = (int64_t)v - o.i.ref;
                is += d2; is2 += (uint64_t)(d2 * d2);
                o.i.mn = v < o.i.mn ? v : o.i.mn; o.i.mx = v > o.i.mx ? v : o.i.mx;
                const int32_t u2 = (int32_t)(((uint64_t)v * CFG_VREF_UV) >> CFG_ADC_BITS) - (int32_t)CFG_INA_REF_UV;
                cur += w.low ? u2 / 4 : u2;
            } else {
                vs += dv; vs2 += (uint64_t)(dv * dv);
                o.v.mn = v < o.v.mn ? v : o.v.mn; o.v.mx = v > o.v.mx ? v : o.v.mx;
                const uint16_t both = v < o.prev ? v : o.prev;
                o.high = both > o.high ? both : o.high;
                o.prev = v;
            }
            const int32_t uv = (int32_t)(((uint64_t)c * CFG_VREF_UV) >> CFG_ADC_BITS) - (int32_t)CFG_INA_REF_UV;
            cur += w.low ? uv / 4 : uv;
        }
        s_twos += twos ? 1u : 0u;
        bool ok = got == m && w.nv == nv && w.i.sum == is && w.v.sum == vs && w.i.sum2 == is2 && w.v.sum2 == vs2 && w.cur == cur &&
                  w.i.mn == o.i.mn && w.i.mx == o.i.mx && w.v.mn == o.v.mn && w.v.mx == o.v.mx && w.prev == o.prev && w.high == o.high;
        for (uint32_t i = 0; i < 1024u; i++) {
            ok = ok && fl[i] == (i < 2u * m ? (tx[i] == wv ? 0x03u : 0x01u) : 0xEEu);
        }
        if (!ok) {
            printf("copy_test FAIL: pairs, case %u, %u of %u\n", k, got, m);
            return 1;
        }
    }
    if (s_twos < 1000u) {
        printf("copy_test FAIL: only %u runs with two current samples in a pair\n", s_twos);
        return 1;
    }
    return 0;
}
/* The mean of a pass, HIGH reads up to 6.1 A. Over 4.295 A it came out 4.295 A too small: the short guard saw 0.2 A at 4.5 */
int means()
{
    ProtectLogic::FoldTrip fold;
    fold.reset();
    bool tripped = false;
    static const uint32_t kN[] = {1u, 3u, 420u, 1000u, 4096u};
    for (const uint32_t n : kN) {
        for (int64_t uaWant = -200000; uaWant <= 6120000; uaWant += 997) {
            int32_t       ua, na;
            const int64_t naWant = uaWant * 1000 + (uaWant < 0 ? -321 : 321), sum = naWant * n;
            SamplePairs::mean(sum, n, ua, na);
            const int64_t off = ua - uaWant, far = (uaWant < 0 ? -uaWant : uaWant) / 30000 + 1;
            const int64_t cap = naWant > 2147483647 ? 2147483647 : naWant, offNa = na - cap;
            if (off > far || off < -far || offNa > 1000 || offNa < -far * 1000) {
                printf("copy_test FAIL: mean of %u samples at %lld uA: %d uA, %d nA\n", n, (long long)uaWant, ua, na);
                return 1;
            }
        }
    }
    for (uint32_t us = 1000u; us < 4000u; us += 250u) {
        int32_t ua, na;
        SamplePairs::mean((int64_t)4500000000 * 100, 100u, ua, na);
        tripped = tripped || fold.sample(us, (uint32_t)ua / 1000u, CFG_ISET_MAX_MA);
    }
    if (!tripped) {
        printf("copy_test FAIL: 4.5 A at the 3.3 A limit, the short guard does not trip\n");
    }
    return tripped ? 0 : 1;
}
}  // namespace

int main()
{
    if (copies() != 0 || pairs() != 0 || means() != 0) {
        return 1;
    }
    printf("copy_test PASS: every offset, 0 to 2048 bytes; every code; 20000 runs of pairs\n");
    return 0;
}
