/*
 * swap_test - board/SwapLogic.h over a raw record (PAS1 frames), as over the ring of the unit.
 *   swap_test <in.bin> <out.bin> [mA uA] [drop N]
 * out.bin: the frames as the unit would send them: codes corrected, lag bit 0x10, the notes in the header from byte 92.
 * mA uA: that much load is put into the codes behind every change first (MID, LOW). drop N: every Nth frame is lost.
 * A second sender takes every frame 3 frames later and must see the same bytes.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "board/SwapLogic.h"
#include "shared/SwapTables.h"

using namespace SwapLogic;

static const Tables kTab = SWAP_TABLES_INIT;
static constexpr uint32_t kRing = 16384u, kMask = kRing - 1u;

static uint32_t u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | u16(p + 2) << 16; }

struct Info {
    uint32_t first, count;
    uint16_t flags, moveAt, relays;
    uint8_t  lag;
    Cal      cal;
    int32_t  midLo, midHi, loUv, hiUv;
    bool     have, marked;
};

struct Frame {
    std::vector<uint8_t> raw;
    Info                 in;
    uint32_t             startUs;
};

struct Env {
    uint16_t       rx[kRing];
    uint8_t        fl[kRing];
    uint8_t        ph[kRing];
    uint32_t       mask = kMask;
    const Tables  *tab  = &kTab;
    std::vector<uint32_t> hint;
    std::deque<Info>      info;   /* frames in the ring, and one ahead */
    std::deque<uint32_t>  starts; /* positions */
    uint64_t taken = 0;
    uint32_t hints() const { return (uint32_t)hint.size(); }
    uint32_t hintAt(uint32_t i) const { return hint[i]; }
    const Info *at(uint32_t pos) const
    {
        for (auto it = info.rbegin(); it != info.rend(); ++it) {
            if (pos - it->first < it->count) {
                return &*it;
            }
        }
        return nullptr;
    }
    bool cal(uint32_t pos, Cal &c) const
    {
        const Info *i = at(pos);
        if (i == nullptr || !i->have) {
            return false;
        }
        c = i->cal;
        return true;
    }
    bool moving(uint32_t pos) const
    {
        const Info *i = at(pos), *j = at(pos + 2048u);
        return (i != nullptr && (i->flags & 0x80u) != 0u) || (j != nullptr && (j->flags & 0x80u) != 0u);
    }
    bool startNear(uint32_t pos) const
    {
        const Info *i = at(pos);
        const uint32_t to = i != nullptr ? i->first + 2u * i->count : pos;
        uint32_t last = 0;
        bool     have = false;
        for (uint32_t s : starts) {
            if ((int32_t)(s - to) < 0) {
                last = s;
                have = true;
            }
        }
        return have && absv((int32_t)(last - pos)) <= 3000;
    }
    bool hand() const { return !info.empty() && (info.back().lag & 0x80u) != 0u; }
    uint32_t phase(uint32_t pos) const { return ph[pos & kMask]; }
    void took(uint32_t, uint8_t, int32_t d) { taken += (uint64_t)absv(d); }
};

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "swap_test <in.bin> <out.bin> [mA uA] [drop N]\n");
        return 2;
    }
    double   mA = 0, uA = 0;
    uint32_t drop = 0;
    for (int i = 3; i < argc; i++) {
        if (std::string(argv[i]) == "drop") {
            drop = atoi(argv[++i]);
        } else {
            mA = atof(argv[i]);
            uA = atof(argv[++i]);
        }
    }
    const int kMid = (int)(mA * 1e-3 * 40.0 / 2.5 * 65536.0 + 0.5), kLow = (int)(uA * 1e-6 * 4000.0 / 2.5 * 65536.0 + 0.5);
    FILE *f = fopen(argv[1], "rb"), *o = fopen(argv[2], "wb");
    if (!f || !o) {
        fprintf(stderr, "cannot open\n");
        return 2;
    }
    static Env   env;
    static State st;
    Engine<Env>  en{st, env};
    std::deque<Frame> q;   /* read, not sent */
    std::deque<std::vector<uint8_t>> late;
    /* the cal turns, as convert.rs takes them */
    int32_t  dg[3] = {0, 0, 0}, overMid = 0;
    bool     marked = false;
    unsigned seen = 0;
    uint64_t agg = 0;   /* page's time, us */
    uint32_t prevSeq = 0, from = 0, nFrames = 0, nLost = 0, run = 0, sent = 0, kinds[4] = {0, 0, 0, 0}, mismatch = 0, addCh = 9, addN = 0;
    uint32_t noted = 0, lateSame = 0, forced = 0;
    bool     first = true;
    auto     readFrame = [&](Frame &fr) -> bool {
        uint8_t h[12];
        if (fread(h, 1, 12, f) != 12 || u32(h) != 0x31534150u) {
            return false;
        }
        const uint32_t hb = u16(h + 6), fb = u32(h + 8);
        fr.raw.resize(fb);
        memcpy(fr.raw.data(), h, 12);
        if (fb < 12 || fread(fr.raw.data() + 12, 1, fb - 12, f) != fb - 12) {
            return false;
        }
        const uint8_t *p = fr.raw.data();
        Info          &n = fr.in;
        n = {};
        n.count = u16(p + 24);
        n.first = u32(p + 20);
        n.flags = (uint16_t)u16(p + 26);
        n.lag   = p[48];
        n.moveAt = hb >= 92 ? (uint16_t)u16(p + 88) : 0;
        n.relays = hb >= 92 ? (uint16_t)u16(p + 90) : 0;
        if ((n.flags & 0x40u) != 0u && n.count != 0) {
            const uint32_t seq = u32(p + 12);
            const int32_t  g24 = (int32_t)(((uint32_t)p[49] << 8 | (uint32_t)p[50] << 16 | (uint32_t)p[51] << 24)) >> 8;
            if (seq & 1u) {
                seen |= 1u << 8;
            } else {
                const uint32_t turn = (seq >> 1) & 7u;
                if (turn < 3) {
                    dg[turn] = g24;
                } else if (turn == 3) {
                    marked  = g24 == 0x7FFFFF;
                    overMid = g24;
                }
                seen |= 1u << turn;
            }
            const int32_t corr = (int32_t)u32(p + 60);
            n.cal   = {corr, corr + (marked ? 0 : overMid), dg[0], dg[1]};
            n.have  = corr != INT32_MIN && (n.flags & 0x08u) != 0u && hb >= 88;
            if (hb >= 88) {
                n.loUv  = (int32_t)u32(p + 64);
                n.hiUv  = (int32_t)u32(p + 68);
                n.midLo = (int32_t)u32(p + 72);
                n.midHi = (int32_t)u32(p + 76);
                n.cal.midNa = corr + (n.midLo + n.midHi) / 2;
            }
        }
        return true;
    };
    /* all turns known before the first change, as the app waits for them */
    {
        Frame fr;
        for (int i = 0; i < 40 && readFrame(fr); i++) {
        }
        fseek(f, 0, SEEK_SET);
    }
    auto send = [&](Frame &fr, bool force) {
        const uint8_t *p  = fr.raw.data();
        const uint32_t hb = u16(p + 6), count = fr.in.count;
        std::vector<uint8_t> out(p, p + fr.raw.size());
        if (count != 0) {
            const uint32_t flagsOff = u32(p + 56), codesOff = u32(p + 52);
            for (uint32_t k = 0; k < count; k++) {   /* the ring's codes go out */
                const uint32_t pos = fr.in.first + k;
                out[codesOff + 2 * k]     = (uint8_t)env.rx[pos & kMask];
                out[codesOff + 2 * k + 1] = (uint8_t)(env.rx[pos & kMask] >> 8);
            }
            out[48] |= 0x10;
            uint8_t        notes[kPerFrame * kNoteBytes];
            const uint32_t n = Engine<Env>{st, env}.notes(fr.in.first, notes);
            if (n != 0) {
                std::vector<uint8_t> x(96 + n * kNoteBytes, 0);
                memcpy(x.data(), out.data(), hb < 92 ? hb : 92);
                x[92] = (uint8_t)n;
                x[93] = 1;
                memcpy(x.data() + 96, notes, n * kNoteBytes);
                const uint32_t nh = (uint32_t)x.size(), grow = nh - hb;
                x.insert(x.end(), out.begin() + hb, out.end());
                auto put16 = [&](uint32_t at, uint32_t v) { x[at] = (uint8_t)v; x[at + 1] = (uint8_t)(v >> 8); };
                auto put32 = [&](uint32_t at, uint32_t v) { put16(at, v); put16(at + 2, v >> 16); };
                put16(6, nh);
                put32(8, (uint32_t)fr.raw.size() + grow);
                put32(52, codesOff + grow);
                put32(56, flagsOff + grow);
                out.swap(x);
                noted += n;
            }
        }
        fwrite(out.data(), 1, out.size(), o);
        sent++;
        forced += force;
        late.push_back(out);
        late.back().insert(late.back().end(), (uint8_t *)&fr.in.first, (uint8_t *)&fr.in.first + 4);
        if (late.size() > 3) {   /* the second sender: the same ring, later */
            std::vector<uint8_t> &l = late.front();
            uint32_t at;
            memcpy(&at, l.data() + l.size() - 4, 4);
            const uint32_t co = u32(l.data() + 52), c = u16(l.data() + 24);
            bool same = true;
            for (uint32_t k = 0; k < c && env.info.back().first - at < kRing - 4096u; k++) {
                same = same && u16(l.data() + co + 2 * k) == env.rx[(at + k) & kMask];
            }
            if (same) {
                lateSame++;
            } else {
                mismatch++;
            }
            late.pop_front();
        }
    };
    uint32_t lastRange = 9;
    for (;;) {
        Frame fr;
        if (!readFrame(fr)) {
            break;
        }
        nFrames++;
        if (drop != 0 && nFrames % drop == 0) {
            nLost++;
            agg += fr.in.count;
            continue;
        }
        const uint8_t *p = fr.raw.data();
        const uint32_t count = fr.in.count, hb = u16(p + 6);
        if (count == 0) {
            continue;
        }
        const uint32_t seq = u32(p + 12), r = u32(p + 16), gap = u32(p + 28);
        const bool     hole = first || r != run || gap != 0 || (seq != prevSeq + 1 && drop == 0) || fr.in.first != (env.info.empty() ? 0 : env.info.back().first + env.info.back().count);
        if (!first && r != run) {
            agg = 0;
        }
        first   = false;
        prevSeq = seq;
        run     = r;
        agg += gap;
        if (hole) {   /* what is still waiting goes out as it is */
            while (!q.empty()) {
                send(q.front(), true);
                q.pop_front();
            }
            late.clear();
            env.info.clear();
            st.begun = 0;
            from     = fr.in.first;
            lastRange = 9;
        }
        env.info.push_back(fr.in);
        while (env.info.size() > 8) {
            env.info.pop_front();
        }
        if (fr.in.moveAt != 0) {
            env.starts.push_back(fr.in.first + ((fr.in.moveAt & 0x7FFF) - 1));
            while (env.starts.size() > 8) {
                env.starts.pop_front();
            }
        }
        const uint8_t *codes = p + u32(p + 52), *flags = p + u32(p + 56);
        (void)hb;
        q.push_back(std::move(fr));
        const Info &in = env.info.back();
        for (uint32_t k = 0; k < count; k++) {
            const uint32_t pos = in.first + k;
            const uint8_t  g   = flags[k];
            uint32_t       c   = u16(codes + 2 * k);
            if (k != 0 || (pos != from)) {
                agg += ran(g);
            } else {
                agg += ran(g);
            }
            env.fl[pos & kMask] = g;
            env.ph[pos & kMask] = (uint8_t)((agg * 4) % 10);
            agg++;
            const uint32_t ch = g & 7u;
            if (ch <= 2u) {
                if (lastRange != 9 && ch != lastRange) {
                    env.hint.push_back(pos - 8u);
                    addCh = ch;
                    addN  = 0;
                }
                lastRange = ch;
                if (good(g)) {
                    addN++;
                    const uint32_t n = addN / 2;   /* as lmwhole: samples of the current, by two */
                    if (c >= 107 && c < 60000) {
                        if (ch == 1 && addCh == 1 && ((n >= 10 && n < 40) || (n >= 200 && n < 300))) {
                            c += kMid;
                        }
                        if (ch == 0 && addCh == 0 && n >= 40 && n < 140) {
                            c += kLow;
                        }
                        c = c > 65000 ? 65000 : c;
                    }
                }
            }
            env.rx[pos & kMask] = (uint16_t)c;
            if ((k & 255u) == 255u || k + 1 == count) {
                if (!st.begun) {
                    en.reset(in.first);
                }
                en.run(pos + 1u, from);
                while (!q.empty() && (int32_t)(st.horizon - (q.front().in.first + q.front().in.count)) >= 0) {
                    send(q.front(), false);
                    q.pop_front();
                }
            }
        }
    }
    while (!q.empty()) {
        send(q.front(), true);
        q.pop_front();
    }
    for (uint32_t k = 0; k < st.written && k < kNotes; k++) {
        kinds[st.note[k].kind]++;
    }
    printf("frames %u (lost %u), sent %u, forced %u, notes in headers %u, changes written %u, left as measured %u\n", nFrames, nLost, sent, forced, noted, st.written, st.left);
    printf("second sender: %u frames the same, %u not\n", lateSame, mismatch);
    fclose(o);
    fclose(f);
    return mismatch != 0;
}
