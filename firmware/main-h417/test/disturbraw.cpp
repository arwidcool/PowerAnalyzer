// disturbraw [+STATE.bin] FILE...: the firmware's DisturbLogic on raw PAS1 records (rawcap2.py). One line per record, one per event.
// OUT+: 1 ms rms at the pin, uV: lowest, median, highest. over: longest run of blocks over the limit.
// +STATE.bin: a second watch sees every record with the ripple of that record (made in the disturbed state) added to OUT+ and 24 V.
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "board/DisturbLogic.h"
using namespace DisturbLogic;
struct Reader {   // every good sample of a PAS1 record
    FILE *f; std::vector<uint8_t> buf; size_t have = 0, pos = 0; bool eof = false; uint64_t idx = 0;
    explicit Reader(const char *n) : f(fopen(n, "rb")), buf(1u << 24) {}
    ~Reader() { if (f) fclose(f); }
    template <class F> void all(F fn) {
        for (;;) {
            if (have - pos < 70000 && !eof) { memmove(buf.data(), buf.data() + pos, have - pos); have -= pos; pos = 0; const size_t g = fread(buf.data() + have, 1, buf.size() - have, f); eof = g == 0; have += g; }
            if (have - pos < 64) return;
            const uint8_t *p = buf.data() + pos; uint32_t h[16]; memcpy(h, p, 64);
            if (h[0] != 0x31534150u) { pos++; continue; }
            if (h[2] < 64 || h[2] > 65536) { pos += 4; continue; }
            if (pos + h[2] > have) return;
            const uint32_t n = h[6] & 0xFFFF; if (n && (h[13] + 2 * n > h[2] || h[14] + n > h[2])) { pos += 4; continue; }
            idx += n ? h[7] : 0;
            for (uint32_t i = 0; i < n; i++, idx++) { const uint8_t fl = p[h[14] + i]; uint16_t c; memcpy(&c, p + h[13] + 2 * i, 2); if (((fl >> 4) & 3) == 0) fn(idx, fl & 7, c); }
            pos += h[2];
        }
    }
};
struct Watch {
    Totals o{}, v{}, m1{}, m2{}; Logic l{}; uint64_t next = 0; uint32_t seed = 1, found = 0, gone = 0, run = 0, longest = 0; double first = -1; std::vector<uint16_t> rms;
    void add(uint64_t idx, uint32_t ch, int32_t c) {
        if (ch == 3 || ch == 4) { Totals &t = ch == 3 ? o : v; const int64_t d = std::min(65535, std::max(0, c)); t.n++; t.sum += d; t.sum2 += (uint64_t)(d * d); }
        if (ch == 1 || ch == 2) { Totals &t = ch == 1 ? m1 : m2; const int64_t d = std::min(65535, std::max(0, c)); t.n++; t.sum += d; t.sum2 += (uint64_t)(d * d); }
        if (idx < next) return;
        seed = seed * 1103515245u + 12345u; next = idx + 480 + (seed >> 16) % 240;   // a loop pass of 0.6 to 0.9 ms
        const uint32_t nb = l.out.n; const Event e = l.step(o, v, m1, m2);
        if (l.out.n != nb && l.lastN) { const uint32_t r = rmsUv(l.lastSp, l.lastN); rms.push_back((uint16_t)r); run = r > CFG_DISTURB_OUT_UV ? run + l.lastN / 400 : 0; longest = std::max(longest, run); }
        if (e == Event::Found && !found++) first = idx / 8e5;
        gone += e == Event::Gone;
    }
};
int main(int argc, char **argv)
{
    std::vector<int16_t> r3, r4; int a = 1;
    if (argc > 1 && argv[1][0] == '+') {
        Reader r(argv[a++] + 1); std::vector<uint16_t> c3, c4; if (!r.f) return 1;
        r.all([&](uint64_t, uint32_t ch, uint16_t c) { if (ch == 3) c3.push_back(c); else if (ch == 4) c4.push_back(c); });
        auto ac = [](const std::vector<uint16_t> &c, std::vector<int16_t> &o) { double m = 0; for (auto x : c) m += x; m /= (double)c.size(); for (auto x : c) o.push_back((int16_t)(x - (int)(m + .5))); };
        ac(c3, r3); ac(c4, r4);
    }
    for (; a < argc; a++) {
        const char *nm = argv[a]; for (const char *p = nm; *p; p++) if (*p == '/' || *p == '\\') nm = p + 1;
        Reader r(argv[a]); if (!r.f) { printf("%s: not opened\n", nm); continue; }
        Watch w, s; size_t i3 = 0, i4 = 0; uint64_t n = 0;
        r.all([&](uint64_t idx, uint32_t ch, uint16_t c) {
            n = idx; w.add(idx, ch, c);
            if (!r3.empty()) s.add(idx, ch, c + (ch == 3 ? r3[i3++ % r3.size()] : ch == 4 ? r4[i4++ % r4.size()] : 0));
        });
        std::sort(w.rms.begin(), w.rms.end()); const size_t k = w.rms.size();
        printf("%-34s %7.1f s  OUT+ %4u %4u %5u uV  in4 %6u  over %6u ms  %s %.2f", nm, n / 8e5, k ? w.rms[0] : 0, k ? w.rms[k / 2] : 0, k ? w.rms[k - 1] : 0, w.v.n, w.longest, w.found ? "DISTURBED" : "normal", w.first);
        if (!r3.empty()) printf("  with ripple: %s %.2f gone %u", s.found ? "FOUND" : "MISSED", s.first, s.gone);
        printf("\n"); fflush(stdout);
    }
}
