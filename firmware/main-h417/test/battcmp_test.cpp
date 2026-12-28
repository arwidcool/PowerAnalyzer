// The unit's battery against the app's: the same type, cells, charge and current give the same voltage.
//   battcmp_test BATT.TXT expected.txt
// BATT.TXT and expected.txt come from the app's own code (state/batttypes.ts, battmath.ts, battend.ts). A line of
// expected.txt: type, cells, charge (0.01 %), current (nA), no-load V, V under that current, charge left at the cut-off (%).
// The unit side is the firmware's: BattFile (the card), BattLogic (what the output is set to), ocvMv and endSoc (screen).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "board/BattLogic.h"
#include "display/BattFile.h"

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    std::vector<uint8_t> d(4096);
    FILE *in = fopen(argv[1], "rb");
    if (!in) return 2;
    d.resize(fread(d.data(), 1, d.size(), in));
    fclose(in);
    BattFile::Type t[BattFile::kMax];
    const uint8_t  n = BattFile::parse(d.data(), (uint32_t)d.size(), t, BattFile::kMax);
    if (n != 9) { printf("FAIL %u types in the file\n", n); return 1; }
    FILE *ex = fopen(argv[2], "r");
    if (!ex) return 2;
    int    k, cells, soc, lines = 0, bad = 0;
    double na, ocv, load, end;
    double worstOpen[9] = {}, worstLoad[9] = {}, worstScreen[9] = {}, worstEnd[9] = {};
    int    count[9] = {};
    while (fscanf(ex, "%d %d %d %lf %lf %lf %lf", &k, &cells, &soc, &na, &ocv, &load, &end) == 7) {
        BattLogic::Pack p = {};
        uint16_t        mv[21];
        for (int i = 0; i < 21; i++) {
            mv[i]   = (uint16_t)(t[k].mv[i] * cells);
            p.uv[i] = mv[i] * 1000u;
        }
        p.capUah  = t[k].capUah;
        p.resUohm = t[k].resUohm * cells;
        p.cutUv   = t[k].cutMv * cells * 1000u;
        p.speed   = 0u;   /* no charge is taken while the resistance settles */
        BattLogic::Batt b;
        b.start(p, (uint32_t)soc * 10000u);
        uint32_t set = b.setUv;
        for (int i = 0; i < 400; i++) set = b.step(p, (int64_t)na, 100000u, 20000000u);
        const double dOpen = fabs(b.openUv * 1e-6 - ocv), dLoad = fabs(set * 1e-6 - load), dScreen = fabs(BattFile::ocvMv(mv, (uint32_t)soc) * 1e-3 - ocv);
        const uint32_t drop = (uint32_t)(na * p.resUohm / 1e9);
        const double   dEnd = fabs(BattFile::endSoc(mv, p.cutUv + drop) / 100.0 - end);
        worstOpen[k]   = fmax(worstOpen[k], dOpen);
        worstLoad[k]   = fmax(worstLoad[k], dLoad);
        worstScreen[k] = fmax(worstScreen[k], dScreen);
        worstEnd[k]    = fmax(worstEnd[k], dEnd);
        count[k]++;
        lines++;
        /* 20 uV on the output, 0.5 mV on the screen's mV figure, 0.02 % of charge at the cut-off */
        if (dOpen > 20e-6 || dLoad > 20e-6 || dScreen > 0.00051 || dEnd > 0.02) {
            if (bad++ < 10) printf("FAIL %s %d cells soc %d na %.0f: open %u want %.6f, set %u want %.6f, end %u want %.4f\n", t[k].name, cells, soc, na, b.openUv, ocv, set, load, BattFile::endSoc(mv, p.cutUv + drop), end);
        }
    }
    fclose(ex);
    printf("%-10s %6s %14s %14s %14s %12s\n", "type", "points", "no-load uV", "under load uV", "screen mV", "cut-off %");
    for (int i = 0; i < 9; i++) printf("%-10s %6d %14.1f %14.1f %14.2f %12.3f\n", t[i].name, count[i], worstOpen[i] * 1e6, worstLoad[i] * 1e6, worstScreen[i] * 1e3, worstEnd[i]);
    printf(bad || lines == 0 ? "battcmp_test: %d of %d FAILED\n" : "battcmp_test: %d of %d differ, pass\n", bad, lines);
    return bad || lines == 0 ? 1 : 0;
}
