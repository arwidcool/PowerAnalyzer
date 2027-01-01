// fat32_test.cpp - host test of the V3F font load path: v3f/Fat32 (root file on FAT32) and display/FontPack, on
// FAT32 images built here with sdcard/FONTS.BIN in fragmented clusters. Build: test/host_tests.bat.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "display/FontPack.h"
#include "display/Fonts.h"
#include "v3f/Fat32.h"

static int g_bad;
#define CHECK(c, what)                                         \
    do {                                                       \
        if (!(c)) {                                            \
            g_bad++;                                           \
            printf("  FAIL %s\n", what);                       \
        } else {                                               \
            printf("  ok   %s\n", what);                       \
        }                                                      \
    } while (0)

static void p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }

struct Image {
    std::vector<uint8_t> d;
    uint32_t vol, spc, fat, data, nextFree = 3u;
    uint8_t *sec(uint32_t lba) { return &d[(size_t)lba * 512u]; }
    uint8_t *clus(uint32_t c) { return sec(data + (c - 2u) * spc); }
};

// FAT32 volume: 512 B sectors, spc per cluster, 1 FAT copy written (the reader uses the first FAT).
static Image build(bool mbr, uint32_t spc, const std::vector<uint8_t> &file, bool withFile, bool fragmented)
{
    Image im;
    im.vol  = mbr ? 2048u : 0u;
    im.spc  = spc;
    const uint32_t clusters = 4000u, fatSz = (clusters + 2u) * 4u / 512u + 1u, rsvd = 32u;
    const uint32_t tot = rsvd + 2u * fatSz + clusters * spc;
    im.d.assign((size_t)(im.vol + tot) * 512u, 0);
    im.fat  = im.vol + rsvd;
    im.data = im.fat + 2u * fatSz;
    if (mbr) {
        uint8_t *m = im.sec(0);
        m[446 + 4] = 0x0C;
        p32(m + 446 + 8, im.vol);
        p32(m + 446 + 12, tot);
        m[510] = 0x55; m[511] = 0xAA;
    }
    uint8_t *v = im.sec(im.vol);
    v[0] = 0xEB; v[1] = 0x58; v[2] = 0x90;
    p16(v + 11, 512); v[13] = (uint8_t)spc; p16(v + 14, rsvd); v[16] = 2; p32(v + 32, tot); p32(v + 36, fatSz);
    p32(v + 44, 2); memcpy(v + 82, "FAT32   ", 8); v[510] = 0x55; v[511] = 0xAA;
    // FAT: media, EOC; root dir = cluster 2 then cluster 3 (two clusters, the file entry in the second)
    p32(im.sec(im.fat), 0x0FFFFFF8u); p32(im.sec(im.fat) + 4, 0x0FFFFFFFu);
    auto setFat = [&](uint32_t c, uint32_t n) { p32(im.sec(im.fat + c * 4u / 512u) + (c * 4u) % 512u, n); };
    setFat(2, 3); setFat(3, 0x0FFFFFFFu);
    // root cluster 2: deleted, long-name part, volume label, then plain files filling it
    uint8_t *r = im.clus(2);
    for (uint32_t i = 0; i < spc * 16u; i++) {
        uint8_t *e = r + i * 32u;
        memcpy(e, "FILLER  TXT", 11);
        e[10] = (char)('A' + i % 26);
    }
    memcpy(r, "\xE5ONTS   BIN", 11);
    memcpy(r + 32, "FONTS   BIN", 11); r[32 + 11] = 0x0F;   // a long-name part with the same bytes: skipped
    memcpy(r + 64, "FONTS   BIN", 11); r[64 + 11] = 0x08;   // a volume label: skipped
    uint8_t *r2 = im.clus(3);
    if (withFile) {
        memcpy(r2, "FONTS   BIN", 11);
        r2[11] = 0x20;
        const uint32_t per = spc * 512u, n = ((uint32_t)file.size() + per - 1u) / per;
        std::vector<uint32_t> chain;
        for (uint32_t i = 0; i < n; i++) {   // fragmented: every other cluster, the second half in reverse
            chain.push_back(fragmented ? (i < n / 2u ? 10u + 2u * i : 3000u - i) : 10u + i);
        }
        p16(r2 + 20, chain[0] >> 16); p16(r2 + 26, chain[0] & 0xFFFFu); p32(r2 + 28, (uint32_t)file.size());
        for (uint32_t i = 0; i < n; i++) {
            setFat(chain[i], i + 1u < n ? chain[i + 1u] : 0x0FFFFFFFu);
            const uint32_t off = i * per, len = (uint32_t)file.size() - off < per ? (uint32_t)file.size() - off : per;
            memcpy(im.clus(chain[i]), &file[off], len);
        }
    }
    // r2 entry 1 stays 0x00: end of directory
    return im;
}

alignas(16) static uint8_t g_buf[65536];
alignas(16) static uint8_t g_sec[512];

static Fat32::Status run(Image &im, uint32_t max, uint16_t maxBlocks, long *reads)
{
    Fat32::begin("FONTS   BIN", g_buf, max, g_sec, maxBlocks);
    *reads = 0;
    for (int guard = 0; guard < 100000 && Fat32::status() == Fat32::Status::Busy; guard++) {
        Fat32::Read r;
        if (!Fat32::want(r)) {
            continue;
        }
        (*reads)++;
        const bool ok = (size_t)(r.lba + r.n) * 512u <= im.d.size() && r.n <= maxBlocks;
        if (ok) {
            memcpy(r.dst, im.sec(r.lba), (size_t)r.n * 512u);
        }
        Fat32::done(ok);
    }
    return Fat32::status();
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "sdcard/FONTS.BIN";
    FILE       *f    = fopen(path, "rb");
    if (!f) {
        printf("cannot open %s\n", path);
        return 2;
    }
    std::vector<uint8_t> pack(70000);
    pack.resize(fread(pack.data(), 1, pack.size(), f));
    fclose(f);
    printf("FONTS.BIN %zu B\n", pack.size());
    long reads;

    for (int mbr = 0; mbr < 2; mbr++) {
        for (uint32_t spc : {1u, 4u, 64u}) {
            Image im = build(mbr != 0, spc, pack, true, true);
            memset(g_buf, 0, sizeof(g_buf));
            const Fat32::Status st = run(im, sizeof(g_buf), 3u, &reads);
            char what[128];
            snprintf(what, sizeof(what), "%s, %u sectors per cluster, fragmented: read %zu B in %ld reads",
                     mbr ? "MBR partition" : "whole-card volume", (unsigned)spc, pack.size(), reads);
            CHECK(st == Fat32::Status::Done && Fat32::size() == pack.size() &&
                      memcmp(g_buf, pack.data(), pack.size()) == 0, what);
        }
    }
    {
        Image im = build(true, 4u, pack, true, false);
        run(im, sizeof(g_buf), 128u, &reads);
        CHECK(FontPack::load(g_buf, Fat32::size()) == FontPack::Status::Ok && Fonts::kMono.count > 0u &&
                  Fonts::kSmallT.track == 1u && Fonts::kSmallT.count == Fonts::kSmall.count,
              "FontPack::load on the bytes read: Ok, fonts bound, kSmallT = kSmall with track 1");
        g_buf[100] ^= 0x40u;
        CHECK(FontPack::load(g_buf, Fat32::size()) == FontPack::Status::BadCrc && Fonts::kMono.count == 0u,
              "one flipped bit: BadCrc, no font bound");
        CHECK(FontPack::load(g_buf, Fat32::size() - 4u) == FontPack::Status::BadHeader, "short file: BadHeader");
    }
    {
        Image im = build(true, 4u, pack, false, false);
        CHECK(run(im, sizeof(g_buf), 128u, &reads) == Fat32::Status::NoFile, "no FONTS.BIN: NoFile");
    }
    {
        Image im = build(true, 4u, pack, true, false);
        CHECK(run(im, 32768u, 128u, &reads) == Fat32::Status::TooBig, "buffer smaller than the file: TooBig");
    }
    {
        Image im = build(true, 4u, pack, true, false);
        im.sec(0)[446 + 4] = 0x07;   // NTFS/exFAT partition type
        CHECK(run(im, sizeof(g_buf), 128u, &reads) == Fat32::Status::NoVolume, "exFAT/NTFS partition: NoVolume");
    }
    {
        Image im = build(true, 4u, pack, true, false);
        std::vector<uint8_t> blank(im.d.size(), 0);
        im.d.swap(blank);
        CHECK(run(im, sizeof(g_buf), 128u, &reads) == Fat32::Status::NoVolume, "blank card: NoVolume");
    }
    for (int mbr = 0; mbr < 2; mbr++) {   /* the last clusters: what the card's write test fills */
        for (uint32_t spc : {1u, 2u, 4u, 64u}) {
            Image im = build(mbr != 0, spc, pack, true, true);
            run(im, sizeof(g_buf), 128u, &reads);
            const uint32_t n = spc == 1u ? 480u : 960u;   /* the volume has 4000 clusters: an eighth of it at most, see Fat32::tail() */
            Fat32::Tail    t = {};
            const uint32_t end = im.data + 4000u * spc;
            bool ok = Fat32::tail(n, t) && t.clusters == (n + spc - 1u) / spc && t.lba + t.clusters * spc == end && end * 512u == im.d.size();
            auto used = [&] {
                uint32_t k = 0u;
                for (uint32_t i = 0; i < t.clusters; i++) {
                    uint32_t v;
                    memcpy(&v, im.sec(t.fatLba) + (t.at + i) * 4u, 4);
                    k += (v & 0x0FFFFFFFu) != 0u;
                }
                return k;
            };
            ok = ok && used() == 0u;
            const uint32_t first = 4002u - t.clusters;
            for (const uint32_t c : {first - 1u, first, 4001u}) {   /* a file just before it, in its first and in its last cluster */
                uint8_t *e = im.sec(im.fat + c / 128u) + c % 128u * 4u, old[4];
                memcpy(old, e, 4);
                p32(e, 0x0FFFFFFFu);
                ok = ok && used() == (c < first ? 0u : 1u);
                memcpy(e, old, 4);
            }
            if (ok) {
                memset(im.sec(t.lba), 0xA5, n * 512u);
            }
            ok = ok && run(im, sizeof(g_buf), 128u, &reads) == Fat32::Status::Done && memcmp(g_buf, pack.data(), pack.size()) == 0;
            char what[96];
            snprintf(what, sizeof(what), "%s, %u per cluster: the last sectors, files there seen, the file whole after", mbr ? "MBR" : "whole card", (unsigned)spc);
            CHECK(ok, what);
        }
    }
    printf("%s\n", g_bad ? "FAT32 FAIL" : "FAT32 PASS");
    return g_bad ? 1 : 0;
}
