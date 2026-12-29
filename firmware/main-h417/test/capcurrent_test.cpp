/* capcurrent_test: board/CapCurrent.h over raw records, as the firmware runs it.
 *   capcurrent_test                     the cases without a record
 *   capcurrent_test <raw.bin> <out.bin> the same record with the list in each frame's header, for the web app's code (pa-dsp devcap) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "board/CapCurrent.h"
#include "board/CapList.h"

using namespace CapCurrent;
static int fails = 0;
#define CK(c, ...) do { if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static constexpr uint32_t kRing = 16384u;
static uint16_t s_code[kRing];
alignas(4) static uint8_t s_flag[kRing];
static Engine   s_e;

template <class T> static T get(const uint8_t *p) { T v; memcpy(&v, p, sizeof(v)); return v; }

/* C, where the frame tells it */
static int32_t turn7(const uint8_t *h, int32_t was)
{
    const uint32_t fl = get<uint16_t>(h + 26), seq = get<uint32_t>(h + 12);
    return (fl & 0x40u) != 0u && (seq & 1u) == 0u && ((seq >> 1) & 7u) == 7u && get<uint16_t>(h + 24) != 0u ? h[49] | h[50] << 8 | h[51] << 16 : was;
}

static int record(const char *from, const char *to)
{
    FILE *f = fopen(from, "rb"), *g = fopen(to, "wb");
    if (f == nullptr || g == nullptr) {
        printf("cannot open\n");
        return 1;
    }
    s_e.reset();
    std::vector<uint8_t> was, now, idle;   /* idle: frames without samples, in their place behind the one that waits */
    int32_t  capNf = 0;
    for (now.resize(64); fread(now.data(), 1, 64, f) == 64 && capNf == 0;) {   /* the page waits for it, then goes over the first frames again */
        capNf = turn7(now.data(), 0);
        fseek(f, (long)get<uint32_t>(now.data() + 8) - 64, SEEK_CUR);
    }
    fseek(f, 0, SEEK_SET);
    uint32_t first = 0u, frames = 0u, lists = 0u, most = 0u, cuts = 0u, seqWas = 0u, maxLen = 0u;
    bool     have = false;
    uint32_t firstWas = 0u;
    const auto put = [&](const Out *o) {
        const auto rest = [&]() { fwrite(idle.data(), 1, idle.size(), g); idle.clear(); };
        if (was.empty()) {
            rest();
            return;
        }
        const uint32_t hb = get<uint16_t>(was.data() + 6), fb = get<uint32_t>(was.data() + 8);
        uint8_t        list[CapList::kMost];
        const uint32_t n = o == nullptr ? 0u : CapList::put(*o, list);
        lists += o != nullptr && o->n != 0u;
        most = n > most ? n : most;
        const uint32_t hb2 = hb + n, fb2 = fb + n;
        memcpy(was.data() + 6, &hb2, 2);
        memcpy(was.data() + 8, &fb2, 4);
        const uint32_t co = get<uint32_t>(was.data() + 52) + n, fo = get<uint32_t>(was.data() + 56) + n;
        memcpy(was.data() + 52, &co, 4);
        memcpy(was.data() + 56, &fo, 4);
        fwrite(was.data(), 1, hb, g);
        fwrite(list, 1, n, g);
        fwrite(was.data() + hb, 1, fb - hb, g);
        rest();
    };
    for (;;) {
        now.resize(64);
        if (fread(now.data(), 1, 64, f) != 64 || memcmp(now.data(), "PAS1", 4) != 0) {
            break;
        }
        const uint32_t fb = get<uint32_t>(now.data() + 8), hb = get<uint16_t>(now.data() + 6), count = get<uint16_t>(now.data() + 24);
        now.resize(fb);
        if (fread(now.data() + 64, 1, fb - 64, f) != fb - 64) {
            break;
        }
        if (count == 0u) {
            idle.insert(idle.end(), now.begin(), now.end());
            seqWas = get<uint32_t>(now.data() + 12);
            continue;
        }
        if (count != kF || hb != 92u) {
            printf("frame of another kind: %u samples, header %u, frame %u\n", count, hb, frames);
            return 1;
        }
        const uint32_t fl = get<uint16_t>(now.data() + 26), seq = get<uint32_t>(now.data() + 12), relays = get<uint16_t>(now.data() + 90);
        first = get<uint32_t>(now.data() + 20);
        if (have && (get<uint32_t>(now.data() + 28) != 0u || seq != seqWas + 1u)) {
            s_e.run = false;   /* lost: the page starts over there too */
        }
        seqWas = seq;
        have   = true;
        const uint32_t at = first % kRing;
        memcpy(s_code + at, now.data() + get<uint32_t>(now.data() + 52), 2u * kF);
        memcpy(s_flag + at, now.data() + get<uint32_t>(now.data() + 56), kF);
        capNf = turn7(now.data(), capNf);   /* the page takes C from there: the same for the comparison */
        In in{};
        in.code    = s_code;
        in.flag    = s_flag;
        in.mask    = kRing - 1u;
        in.first   = first;
        in.corrNa  = get<int32_t>(now.data() + 60);
        in.capNf   = capNf;
        in.startAt = get<uint16_t>(now.data() + 88);
        in.slope   = (fl & 8u) != 0u;
        in.move    = (fl & 0x80u) != 0u;
        in.known   = (fl & 0x40u) != 0u;
        in.fixed   = (now[48] & 0x80u) != 0u;
        in.timed   = (relays & 0x1000u) != 0u;
        s_e.put(in);
        maxLen = s_e.len > maxLen ? s_e.len : maxLen;
        cuts   = s_e.nCut > cuts ? s_e.nCut : cuts;
        put(s_e.find(firstWas));
        firstWas = first;
        was      = now;
        frames++;
    }
    put(nullptr);
    fclose(f);
    fclose(g);
    printf("%u frames, %u with values, longest list %u bytes, most cuts %u, state %u bytes\n", frames, lists, most, cuts, (unsigned)sizeof(Engine));
    return 0;
}

static void numbers()
{
    double worst = 0;
    for (double x = 1e-6; x < 1e24; x *= 1.0371) {
        const float  f = (float)x;
        const double a = fabs((double)inv(f) * f - 1.0), b = fabs((double)root(f) / sqrt((double)f) - 1.0);
        worst = a > worst ? a : worst;
        worst = b > worst ? b : worst;
    }
    CK(worst < 4e-7, "1/x and root: %g", worst);
    CK(fabs(real(-1234567890123456ll) / -1234567890123456.0 - 1.0) < 2e-7, "real");
    printf("1/x and root: %.2g off at most\n", worst);
}

int main(int argc, char **argv)
{
    if (argc == 3) {
        return record(argv[1], argv[2]);
    }
    numbers();
    printf(fails ? "%d FAILED\n" : "capcurrent_test: all pass\n", fails);
    return fails != 0;
}
