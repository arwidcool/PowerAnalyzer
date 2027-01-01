// cardtail_test.cpp - the end of the card belongs to the sample stream (v3f/SdSpill, Fat32::tail) or to the files (v3f/FatW), never to both.
// Cards of 4 to 128 MB are filled to the last byte with the real FatW.cpp; no cluster of the stream's part may be taken. Build: test/host_tests.bat.
#include <stdio.h>
#include <string.h>

#include <vector>

#include "board_config.h"
#include "v3f/Fat32.h"
#include "v3f/FatW.h"

static std::vector<uint8_t> g_disk;
static void p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }
static uint32_t u32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint32_t g_rsvd = 32u, g_fatSz, g_clusters;
static void format(uint32_t sectors, uint32_t spc)   // an empty FAT32 volume without a partition table
{
    g_fatSz    = (sectors / spc + 2u + 127u) / 128u;
    g_clusters = (sectors - g_rsvd - 2u * g_fatSz) / spc;
    g_disk.assign((size_t)sectors * 512u, 0);
    uint8_t *v = g_disk.data();
    v[0] = 0xEB; v[1] = 0x58; v[2] = 0x90;
    p16(v + 11, 512u); v[13] = (uint8_t)spc; p16(v + 14, g_rsvd); v[16] = 2u; p32(v + 32, sectors); p32(v + 36, g_fatSz); p32(v + 44, 2u);
    memcpy(v + 82, "FAT32   ", 8); v[510] = 0x55; v[511] = 0xAA;
    for (uint32_t k = 0; k < 2u; k++) {
        uint8_t *f = v + (size_t)(g_rsvd + k * g_fatSz) * 512u;
        p32(f, 0x0FFFFFF8u); p32(f + 4, 0x0FFFFFFFu); p32(f + 8, 0x0FFFFFFFu);
    }
}
static FatW::Res wait()
{
    for (;;) {
        FatW::Io io;
        while (FatW::want(io)) {
            uint8_t *d = &g_disk[(size_t)io.lba * 512u];
            if (io.write) memcpy(d, io.buf, io.n * 512u); else memcpy(io.buf, d, io.n * 512u);
            FatW::done(true);
        }
        const FatW::Res r = FatW::result();
        if (r != FatW::Res::Busy) return r;
    }
}

int main()
{
    int bad = 0;
    alignas(16) static uint8_t work[FatW::kWork], sector[512], data[65536];
    static const uint32_t kMB[] = {4u, 8u, 9u, 12u, 16u, 24u, 31u, 33u, 64u, 125u, 128u}, kSpc[] = {1u, 8u};
    for (const uint32_t mb : kMB) for (const uint32_t spc : kSpc) {
        format(mb * 2048u, spc);
        Fat32::begin("NOFILE  TXT", nullptr, 0u, sector, 1u);   // as the start of a card does: the volume is known then
        Fat32::Read r;
        while (Fat32::want(r)) { memcpy(r.dst, &g_disk[(size_t)r.lba * 512u], r.n * 512u); Fat32::done(true); }
        Fat32::Tail t = {};
        const bool mine = Fat32::tail(CFG_SPILL_SECTORS, t);
        FatW::init(work, 128u);
        bool ok = FatW::create(nullptr, "BIG     BIN") && wait() == FatW::Res::Ok;
        for (uint32_t n = sizeof data; ok && n >= 512u;) {   // full to the last cluster
            ok = FatW::append(data, n);
            const FatW::Res w = wait();
            n = w == FatW::Res::Full ? n / 2u : n;
            ok = ok && (w == FatW::Res::Ok || w == FatW::Res::Full);
        }
        uint32_t used = 0u, first = g_clusters + 2u - t.clusters, both = 0u;
        for (uint32_t c = 3u; c < g_clusters + 2u; c++) {
            const bool u = u32(&g_disk[(size_t)g_rsvd * 512u + c * 4u]) != 0u;
            used += u;
            both += mine && u && c >= first;
        }
        printf("  %3u MB, %u blocks a cluster: the stream's part %s, files filled %u of %u clusters, %u of them in that part\n", (unsigned)mb, (unsigned)spc,
               mine ? "used" : "off", (unsigned)used, (unsigned)g_clusters, (unsigned)both);
        bad += !ok || both != 0u || (mb >= 64u && !mine);
    }
    printf(bad ? "CARD TAIL TEST FAIL: %d\n" : "CARD TAIL TEST PASS\n", bad);
    return bad ? 1 : 0;
}
