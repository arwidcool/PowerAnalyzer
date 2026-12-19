/* capfit: refit of the soak branch weights of the capacitor model (board/CapLogic.h) on page readings taken with the
 * band off and nothing on the posts, where every reading at rest should be 0.
 *   capfit <nf: 17 numbers, comma separated> <ridge> <fit rows: s V nA> [more fit files] [-- test files]
 * A huge ridge (1e30) keeps the weights: the 'now' column then shows the model as it is. LOWUV in the environment = 'cal low'.
 * The model is linear in the weights: one run per weight gives its share, least squares gives the change.
 * Only readings with OUT+ standing still count, so the charging current of the ramps drops out. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#include "board/CapLogic.h"
#include "board_config.h"
struct Row { double t, v, na; };
static const int kP = 2 * CapLogic::kN;   /* the branch weights; the capacitor itself stays */
static std::vector<Row> load(const char *p)
{
    std::vector<Row> r;
    FILE *f = fopen(p, "r");
    Row x;
    while (f && fscanf(f, "%lf %lf %lf", &x.t, &x.v, &x.na) == 3) r.push_back(x);
    if (f) fclose(f);
    return r;
}
static std::vector<double> run(const std::vector<Row> &r, const int16_t *nf)
{
    std::vector<double> o(r.size(), 0.0);
    CapLogic::Model m = {};
    m.rest((int32_t)(r[0].v * 1e6));
    for (size_t i = 1; i < r.size(); i++) {
        int n = (int)((r[i].t - r[i - 1].t) * 1000.0 + 0.5);
        if (n > 4000) n = 4000;
        const bool src = r[i].v > 0.3;
        double sum = 0;
        for (int j = 1; j <= n; j++) {
            const double v = src && r[i - 1].v > 0.3 ? r[i - 1].v + (r[i].v - r[i - 1].v) * j / n : r[i].v;
            m.step(nf, (int32_t)(v * 1e6), 1000u, src, false, CFG_CAP_STILL_UV, CFG_CAP_TAIL_US, CFG_CAP_LAG_US);
            sum += m.na;
        }
        o[i] = n > 0 ? sum / n : 0;
    }
    return o;
}
static bool rest(const std::vector<Row> &r, size_t i)
{
    if (i < 5 || r[i].v < 0.4 || (r[i].v > 3.2 && r[i].v < 3.4)) return false;
    for (size_t k = 1; k <= 5; k++) if (fabs(r[i].v - r[i - k].v) > 0.003) return false;
    return true;
}
struct Set { std::vector<Row> r; std::vector<double> m0; std::vector<std::vector<double>> b; };
static double g_split = 1e30;   /* SPLIT in the environment: rows before it are fitted, rows after it only checked */
static void stats(const char *name, const Set &s, const double *d, double t0, double t1)
{
    double a = 0, b = 0, wa = 0, wb = 0; int n = 0, oa = 0, ob = 0;
    for (size_t i = 0; i < s.r.size(); i++) {
        if (!rest(s.r, i) || s.r[i].t < t0 || s.r[i].t >= t1) continue;
        double e = s.r[i].na, f = e;
        for (int j = 0; j < kP; j++) f -= d[j] * s.b[j][i];
        a += e * e; b += f * f; n++;
        if (fabs(e) > wa) wa = fabs(e);
        if (fabs(f) > wb) wb = fabs(f);
        if (fabs(e) > 100) oa++;
        if (fabs(f) > 100) ob++;
    }
    printf("%-28s rest readings %5d  rms %6.1f -> %6.1f nA  worst %5.0f -> %5.0f  over 100 nA %4d -> %4d\n", name, n, sqrt(a / (n ? n : 1)),
           sqrt(b / (n ? n : 1)), wa, wb, oa, ob);
}
int main(int argc, char **argv)
{
    if (argc < 4) return 1;
    int16_t nf[CapLogic::kNf];
    { char *p = argv[1]; for (int i = 0; i < CapLogic::kNf; i++) { nf[i] = (int16_t)strtol(p, &p, 10); if (*p == ',') p++; } }
    const double ridge = atof(argv[2]);
    if (getenv("SPLIT")) g_split = atof(getenv("SPLIT"));
    const int lowAlt = getenv("LOWUV") ? atoi(getenv("LOWUV")) : CapLogic::kLowUv;   /* the low part, as 'cal low' */
    std::vector<Set> S; std::vector<const char *> N; int nfit = 0; bool test = false;
    const bool sym = getenv("SYM") != nullptr;   /* SYM in the environment: one weight per branch, fitted from nothing;
                                                    * the 'now' column is then the reading with no branches at all */
    for (int a = 3; a < argc; a++) {
        if (strcmp(argv[a], "--") == 0) { test = true; continue; }
        Set s; s.r = load(argv[a]);
        if (s.r.size() < 10) { printf("no rows in %s\n", argv[a]); return 1; }
        CapLogic::g_lowUv = CapLogic::kLowUv;   /* as the board took the record */
        s.m0 = run(s.r, nf);
        if (lowAlt != CapLogic::kLowUv) {       /* the readings as the other setting would have shown them */
            CapLogic::g_lowUv = lowAlt;
            const std::vector<double> m1 = run(s.r, nf);
            for (size_t i = 0; i < m1.size(); i++) s.r[i].na -= m1[i] - s.m0[i];
            s.m0 = m1;
        }
        if (sym) {   /* one weight per branch, from nothing: the reading with the board's branches put back */
            int16_t z[CapLogic::kNf] = {}; z[kP] = nf[kP];
            const int keep = getenv("KEEP") ? atoi(getenv("KEEP")) : 0;   /* the slowest KEEP branches stay at the board's mean */
            for (int k = kP / 2 - keep; k < kP / 2; k++) z[2 * k] = z[2 * k + 1] = (int16_t)((nf[2 * k] + nf[2 * k + 1]) / 2);
            const int fast = getenv("FAST") ? atoi(getenv("FAST")) : 0;   /* the fastest FAST branches stay as the board has them, up and down apart */
            for (int k = 0; k < fast; k++) { z[2 * k] = nf[2 * k]; z[2 * k + 1] = nf[2 * k + 1]; }
            if (getenv("SLOWASIS")) for (int k = kP / 2 - keep; k < kP / 2; k++) { z[2 * k] = nf[2 * k]; z[2 * k + 1] = nf[2 * k + 1]; }
            const std::vector<double> r0 = run(s.r, z);
            for (size_t i = 0; i < r0.size(); i++) s.r[i].na += s.m0[i] - r0[i];
            for (int k = 0; k < kP / 2; k++) {
                if (k >= kP / 2 - keep || k < fast) { s.b.push_back(std::vector<double>(s.r.size(), 0.0)); continue; }
                int16_t t[CapLogic::kNf]; memcpy(t, z, sizeof(t)); t[2 * k] = t[2 * k + 1] = 200;
                std::vector<double> m = run(s.r, t);
                for (size_t i = 0; i < m.size(); i++) m[i] = (m[i] - r0[i]) / 200.0;
                s.b.push_back(m);
            }
            for (int k = kP / 2; k < kP; k++) s.b.push_back(std::vector<double>(s.r.size(), 0.0));
        } else
        for (int j = 0; j < kP; j++) {
            int16_t t[CapLogic::kNf]; memcpy(t, nf, sizeof(t)); t[j] = (int16_t)(t[j] + 200);
            std::vector<double> m = run(s.r, t);
            for (size_t i = 0; i < m.size(); i++) m[i] = (m[i] - s.m0[i]) / 200.0;
            s.b.push_back(m);
        }
        S.push_back(s); N.push_back(argv[a]);
        if (!test) nfit++;
        fflush(stdout);
    }
    double A[kP][kP + 1]; memset(A, 0, sizeof(A));
    for (int q = 0; q < nfit; q++) {
        const Set &s = S[q];
        for (size_t i = 0; i < s.r.size(); i++) {
            if (!rest(s.r, i) || s.r[i].t >= g_split) continue;
            for (int j = 0; j < kP; j++) {
                for (int k = 0; k < kP; k++) A[j][k] += s.b[j][i] * s.b[k][i];
                A[j][kP] += s.b[j][i] * s.r[i].na;   /* shown = reading - model: more model takes the reading down */
            }
        }
    }
    for (int j = 0; j < kP; j++) A[j][j] += ridge;
    for (int c = 0; c < kP; c++) {
        int p = c;
        for (int r2 = c + 1; r2 < kP; r2++) if (fabs(A[r2][c]) > fabs(A[p][c])) p = r2;
        for (int k = 0; k <= kP; k++) { const double t = A[c][k]; A[c][k] = A[p][k]; A[p][k] = t; }
        for (int r2 = 0; r2 < kP; r2++) {
            if (r2 == c || A[c][c] == 0) continue;
            const double f = A[r2][c] / A[c][c];
            for (int k = c; k <= kP; k++) A[r2][k] -= f * A[c][k];
        }
    }
    double d[kP];
    printf("weights, nF up/down per branch: now -> fitted\n");
    for (int j = 0; j < kP; j++) {
        d[j] = A[j][j] != 0 ? A[j][kP] / A[j][j] : 0;
        d[j] = floor(d[j] + 0.5);
        if (sym) { if (j < kP / 2) printf("  tau %8.2f s  weight %6.0f\n", CapLogic::kTauUs[j] / 1e6, d[j]); continue; }
        if (j % 2 == 1) printf("  tau %8.2f s  up %6d -> %6.0f   down %6d -> %6.0f\n", CapLogic::kTauUs[j / 2] / 1e6, nf[j - 1], nf[j - 1] + d[j - 1], nf[j], nf[j] + d[j]);
    }
    printf("nf:");
    for (int j = 0; j < CapLogic::kNf; j++) printf("%s%d", j ? "," : " ", j < kP ? (int)(nf[j] + d[j]) : nf[j]);
    printf("\n");
    for (size_t q = 0; q < S.size(); q++) {
        if (g_split < 1e29) {
            stats("fitted part", S[q], d, -1e30, g_split);
            stats("checked part", S[q], d, g_split, 1e30);
        } else {
            stats(N[q], S[q], d, -1e30, 1e30);
        }
    }
    return 0;
}
