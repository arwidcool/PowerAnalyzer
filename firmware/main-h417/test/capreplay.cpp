/* The firmware's CapLogic on recorded steps (docs/bringup/S19-data, 1 ms data): capreplay FILE [show] [loadUa] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include "board/CapLogic.h"
#include "board_config.h"
static const int16_t nf[CapLogic::kNf] = {413, 1511, 419, -660, 542, 597, 485, 453, 594, 441, 653, 523, -699, -1230, 4442, 9157, 4650};
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    const bool show = argc > 2 && argv[2][0] == 's';
    const int load = argc > 3 ? atoi(argv[3]) * 1000 : 0;   /* comes 5 ms after the start of every step, goes at its end */
    int sl[3] = {CFG_CAP_SLACK_NA_V};   /* capreplay FILE n 0 20000 8000 500: try others */
    for (int i = 0; i < 3 && argc > 4 + i; i++) sl[i] = atoi(argv[4 + i]);
    int h[2], steps = 0, over[3] = {0, 0, 0}; double worst[3] = {0, 0, 0};
    for (int rec = 0; fread(h, 4, 2, f) == 2; rec++) {
        const int n = h[0]; std::vector<int> e(h[1]), d[7];
        fread(e.data(), 4, h[1], f);
        for (auto &v : d) { v.resize(n); fread(v.data(), 4, n, f); }
        CapLogic::Model m{}; CapLogic::Clean c{}; std::vector<double> o(n); int top0 = 0;
        static const int32_t kB[3] = {CFG_CAP_BAND_NA, CFG_CAP_BAND_MID_NA, CFG_CAP_BAND_HIGH_NA};
        size_t j = 0;
        for (int i = 0; i < n; i++) {
            while (j + 1 < e.size() && i >= e[j + 1]) j++;
            const int add = load && i > e[j] + 5 && i >= e[0] ? load : 0;
            const int l = d[2][i], mi = d[3][i], hi = d[4][i], top = hi ? 2 : mi ? 1 : 0;
            m.step(nf, d[0][i], 1000u, true, d[6][i] != 0, d[6][i] != 0 ? CFG_CAP_MOVE_UV : CFG_CAP_STILL_UV, CFG_CAP_TAIL_US, CFG_CAP_LAG_US);
            c.step(d[1][i] + add, l + mi + hi != 0, l && !mi && !hi, (l != 0) + (mi != 0) + (hi != 0) > 1, d[6][i] != 0, m,
                   {kB[top > top0 ? top : top0], CFG_CAP_BAND_PM, CFG_CAP_BAND_ACC_PM, {sl[0], sl[1], sl[2]}, CFG_CAP_ARM_NA, d[5][i], CFG_CAP_QUIET_NA, CFG_CAP_RECOVER}, 1000u);
            top0 = top; o[i] = (c.na - add) * 1e-3;
        }
        for (size_t s = 0; s + 1 < e.size(); s++) {
            double w[3] = {0, 0, 0}; const int W[3] = {100, 20, 1}; const int a0 = e[s] + (load ? 30 : 0);
            for (int q = 0; q < 3; q++) for (int i = a0; i + W[q] <= e[s + 1]; i++) { double t = 0; for (int k = 0; k < W[q]; k++) t += o[i + k]; t /= W[q]; if (fabs(t) > fabs(w[q])) w[q] = t; }
            if (s) { steps++; for (int q = 0; q < 3; q++) { if (fabs(w[q]) > (q ? 1.0 : 0.5)) over[q]++; if (fabs(w[q]) > fabs(worst[q])) worst[q] = w[q]; } }
            if (load && s && d[0][e[s + 1] - 5] > d[0][e[s] - 2]) {   /* upwards: is the load shown, and when */
                static const int T[5] = {50, 150, 300, 600, 1000}; static double mx[5]; static int cnt = 0; cnt++;
                for (int q = 0; q < 5; q++) { double t = 0; for (int k = 0; k < 100; k++) t += o[e[s] + T[q] + k]; t = fabs(t / 100); if (t > mx[q]) mx[q] = t; }
                if (cnt == 20) printf("load %d uA, upward steps, worst error in 0.1 s at 50 150 300 600 1000 ms: %.2f %.2f %.2f %.2f %.2f uA\n", load / 1000, mx[0], mx[1], mx[2], mx[3], mx[4]);
            }
            if (show && s && fabs(w[2]) > 9) { for (int i = e[s], k = 0; i < e[s + 1] && k < 4; i++) if (fabs(o[i]) > 9) { k++; printf("  rec %d %.1f V, ms %d: V %.4f I %.1f n %d %d %d moving %d shown %.1f\n", rec, d[0][e[s + 1] - 5] * 1e-6, i - e[s], d[0][i] * 1e-6, d[1][i] * 1e-3, d[2][i], d[3][i], d[4][i], d[6][i], o[i]); } }
            if (show && s && 0) printf("%d: %5.1f>%5.1f  %+6.2f %+6.2f %+6.2f\n", rec, d[0][e[s] - 2] * 1e-6, d[0][e[s + 1] - 5] * 1e-6, w[0], w[1], w[2]);
        }
    }
    printf("%d steps. worst 100/20/1 ms %+.2f %+.2f %+.2f uA, over 0.5/1/1: %d %d %d\n", steps, worst[0], worst[1], worst[2], over[0], over[1], over[2]);
}
