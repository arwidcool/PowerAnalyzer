// A BATT.TXT for the host tests: the app's nine types and their values, straight curves (the real curves live in the app's
// build only). PA_BATT=<file> reads a real one instead, for pictures and the comparison.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "panel_crc.h"

struct BattRow { const char *name, *id; uint32_t capUah, resUohm, cutMv, loMv, hiMv; };
static const BattRow kBattRows[] = {
    {"NMC (NCM)", "nmc", 2500000, 30000, 3000, 3000, 4200},     {"NCA", "nca", 3350000, 50000, 2800, 2500, 4150},
    {"LiPo", "lipo", 740000, 100000, 3000, 3000, 4170},          {"LFP", "lfp", 1500000, 30000, 2800, 2760, 3530},
    {"LTO", "lto", 1300000, 5000, 1800, 1500, 2560},             {"NiMH", "nimh", 2000000, 25000, 1000, 1000, 1430},
    {"Alkaline", "alkaline", 2500000, 150000, 900, 800, 1500},   {"CR2032", "cr2032", 225000, 15000000, 2100, 2050, 2975},
    {"Lead-acid", "lead", 7000000, 30000, 1900, 1980, 2100},
};

static void battSeal(std::vector<uint8_t> &f)
{
    const uint32_t crc = PanelCrc::words(PanelCrc::kInit, f.data() + 64, (uint32_t)(f.size() - 64) / 4u);
    char h[65];
    snprintf(h, sizeof(h), "PABATT01 %03u 0160 %08x%37s", (unsigned)((f.size() - 64) / 160), (unsigned)crc, "");
    h[63] = '\n';
    memcpy(f.data(), h, 64);
}

static std::vector<uint8_t> battMake()
{
    if (const char *p = getenv("PA_BATT")) {
        std::vector<uint8_t> d(4096);
        FILE *in = fopen(p, "rb");
        d.resize(in ? fread(d.data(), 1, d.size(), in) : 0);
        if (in) fclose(in);
        return d;
    }
    std::vector<uint8_t> f(64, ' ');
    for (const BattRow &r : kBattRows) {
        char rec[161];
        int  n = snprintf(rec, sizeof(rec), "%-16s%-8s%010u%010u%05u", r.name, r.id, (unsigned)r.capUah, (unsigned)r.resUohm, (unsigned)r.cutMv);
        for (uint32_t i = 0; i < 21; i++) n += snprintf(rec + n, sizeof(rec) - n, "%05u", (unsigned)(r.loMv + (r.hiMv - r.loMv) * i / 20));
        std::string s(rec);
        s.resize(159, ' ');
        s += '\n';
        f.insert(f.end(), s.begin(), s.end());
    }
    battSeal(f);
    return f;
}
