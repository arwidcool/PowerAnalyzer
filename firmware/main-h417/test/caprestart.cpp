/* caprestart: the capacitor model (board/CapLogic.h) through an off time, on page readings taken with the band off.
 *   caprestart <rows: s V nA> <X,S[,low uV]> [...]
 * Per switch-on: what was shown by time after it, and what the same reading shows with 'cal empty X S'. Only the
 * difference of two model runs is used, so the charging current of the ramp drops out. */
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include "board/CapLogic.h"
#include "board_config.h"
static const int16_t nf[CapLogic::kNf] = {413, 1511, 419, -660, 542, 597, 485, 453, 594, 441, 653, 523, -699, -1230, 4442, 9157, 4650};
struct Row { double t, v, na; };
int main(int argc, char **argv)
{
    std::vector<Row> r;
    FILE *f = fopen(argv[1], "r");
    Row x;
    while (f && fscanf(f, "%lf %lf %lf", &x.t, &x.v, &x.na) == 3) r.push_back(x);
    const int nk = argc - 2;
    std::vector<std::vector<double>> mod(nk + 1, std::vector<double>(r.size(), 0.0));
    for (int k = 0; k <= nk; k++) {
        unsigned X = 0, S = 0;
        int L = CapLogic::kLowUv;
        if (k > 0) sscanf(argv[k + 1], "%u,%u,%d", &X, &S, &L);
        CapLogic::g_lowUv = L;
        CapLogic::g_emptyX = (uint16_t)X;
        CapLogic::g_emptyS = (uint16_t)S;
        CapLogic::Model m = {};
        m.rest((int32_t)(r[0].v * 1e6));
        for (size_t i = 1; i < r.size(); i++) {
            const int n = (int)((r[i].t - r[i - 1].t) * 1000.0 + 0.5);
            const bool src = r[i].v > 0.3;
            double sum = 0;
            for (int j = 1; j <= n; j++) {
                const double v = src && r[i - 1].v > 0.3 ? r[i - 1].v + (r[i].v - r[i - 1].v) * j / n : r[i].v;
                m.step(nf, (int32_t)(v * 1e6), 1000u, src, false, CFG_CAP_STILL_UV, CFG_CAP_TAIL_US, CFG_CAP_LAG_US);
                sum += m.na;
            }
            mod[k][i] = n > 0 ? sum / n : 0;
        }
    }
    static const double B[][2] = {{0.3, 1}, {1, 2}, {2, 4}, {4, 6}, {6, 10}, {10, 15}};
    for (size_t i = 1; i < r.size(); i++) {
        if (!(r[i].v > 0.3 && r[i - 1].v <= 0.3)) continue;
        size_t e = i;
        while (e < r.size() && r[e].v > 0.3) e++;
        size_t o = i - 1;
        while (o > 0 && r[o - 1].v <= 0.3) o--;
        printf("on at %.1f s, %.2f V, after %.1f s off, on for %.1f s\n", r[i].t, r[i + 3 < r.size() ? i + 3 : i].v, r[i].t - r[o].t, r[e - 1].t - r[i].t);
        for (int k = 0; k <= nk; k++) {
            printf("  %-8s", k == 0 ? "shown" : argv[k + 1]);
            for (const auto &b : B) {
                double s = 0; int n = 0;
                for (size_t j = i; j < e; j++) {
                    const double dt = r[j].t - r[i].t;
                    if (dt >= b[0] && dt < b[1]) { s += r[j].na - (mod[k][j] - mod[0][j]); n++; }
                }
                if (n) printf(" %g-%g s %+6.0f", b[0], b[1], s / n); 
            }
            printf("\n");
        }
    }
    return 0;
}
