/* capraw: the firmware's capacitor model and step tracker (board/CapLogic.h) on raw captures, every ms of them.
 *   capraw <nf0,..,nf16> <soak up[,down] 1/1000> <cap.bin> [<cap.bin> ...] [show <step> <ms> [every]] [load <nA> <step> <ms>]
 * Reads <cap.bin>.ms.csv (tools/raw/rawdec) and <cap.bin>.ev (rawcap2.py). Relay closed, nothing on the posts.
 * Zero: per dwell the reading less the model over its last 2 s, so the model is taken as right at the end of each dwell;
 * a dwell under 8 s takes it from the long dwells around its voltage. Between two dwells along OUT+.
 * Per step: the worst 0.1 s mean shown in the first 1.5 s, then by time after the step what is shown, the plain reading
 * (less the model, no step tracker) and the plain one as a share of the model's gross soak current.
 * CAPRAW_DUMP set: the model's current per ms goes to <cap.bin>.model.csv.
 * load: a made-up DUT current from <ms> after step <step> on, to see that it shows. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <sys/stat.h>
#include "board/CapLogic.h"
#include "board_config.h"

struct Step { int t0, tEnd, mvEnd; double from, to; int lvl, vLvl; bool weak; };
struct Cap {
    std::string bin; int N = 0, offMs = 0;
    std::vector<int> uv, raw, rng, cnt;
    std::vector<Step> steps;
};
static const int W[][2] = {{30, 60}, {60, 100}, {100, 200}, {200, 400}, {400, 700}, {700, 1000}, {1000, 2000}, {2000, 3000}, {3000, 5000}, {5000, 7000},
                           {7000, 10000}, {10000, 15000}, {15000, 20000}, {20000, 30000}, {30000, 50000}, {50000, 80000}, {80000, 120000}};
static const int NW = (int)(sizeof W / sizeof W[0]);

static bool load(Cap &c)
{
    FILE *f = fopen((c.bin + ".ms.csv").c_str(), "r");
    if (!f) { printf("no %s.ms.csv\n", c.bin.c_str()); return false; }
    char l[400]; fgets(l, sizeof l, f);
    while (fgets(l, sizeof l, f)) {
        double mv = 0, r = 0; int t = 0, g = 9, n = 0;
        const int got = sscanf(l, "%d,%lf,%d,%d,%lf", &t, &mv, &g, &n, &r);
        if (got < 4) continue;
        c.uv.push_back((int)lround(mv * 1000.0)); c.rng.push_back(g); c.cnt.push_back(got >= 5 ? n : 0); c.raw.push_back(got >= 5 ? (int)lround(r) : 0);
    }
    fclose(f);
    c.N = (int)c.uv.size();
    struct _stat64 st; if (_stat64(c.bin.c_str(), &st) != 0) { printf("no %s\n", c.bin.c_str()); return false; }
    const double bpm = (double)st.st_size / c.N;
    struct Ev { int ms; double v; int kind; };
    std::vector<Ev> ev;
    f = fopen((c.bin + ".ev").c_str(), "r"); if (!f) { printf("no .ev\n"); return false; }
    while (fgets(l, sizeof l, f)) {
        double t = 0, by = 0; char kind[16] = "", a[32] = "", b[32] = "";
        if (sscanf(l, "%lf %lf %15s %31s %31s", &t, &by, kind, a, b) < 5) continue;
        if (strcmp(a, "vout") == 0) ev.push_back({(int)(by / bpm), atof(b), 0});
        else if (strcmp(a, "OUTP") == 0) ev.push_back({(int)(by / bpm), 0, strcmp(b, "ON") == 0 ? 1 : 2});
    }
    fclose(f);
    int onMs = -1; double want = 0; c.offMs = c.N;
    for (size_t e = 0; e < ev.size(); e++) {
        if (ev[e].kind == 2) { if (onMs >= 0) { c.offMs = ev[e].ms - 50; break; } continue; }
        if (ev[e].kind == 0) want = ev[e].v;
        if (ev[e].kind == 1 && onMs < 0) onMs = ev[e].ms;
        if (onMs < 0 || want <= 0) continue;
        const int a = ev[e].ms - 30 < 60 ? 60 : ev[e].ms - 30;
        double ref = 0; for (int i = a - 50; i < a - 10; i++) ref += c.uv[i]; ref /= 40;
        int t0 = -1;
        for (int i = a; i < a + 900 && i < c.N; i++) if (fabs(c.uv[i] - ref) > 5000) { t0 = i - 1; break; }
        if (t0 < 0) continue;
        if (!c.steps.empty() && t0 - c.steps.back().t0 < 50) { c.steps.back().to = want; continue; }
        c.steps.push_back({t0, 0, 0, ref / 1e6, want, 0, 0, false});
    }
    for (size_t s = 0; s < c.steps.size(); s++) {
        Step &x = c.steps[s];
        x.tEnd = s + 1 < c.steps.size() ? c.steps[s + 1].t0 : c.offMs;
        x.mvEnd = x.t0 + (int)ceil(fabs(x.to - x.from)) + 1;   /* the setpoint walks 1 V per ms */
    }
    return !c.steps.empty();
}

struct Run { std::vector<int> shown, plain, gross, na, slow; };

/* pass 1: the model alone, for the dwell levels. pass 2: all of it. */
static void run(Cap &c, const int16_t *nf, Run &r, int showStep, int showMs, int showEvery, int loadNa, int loadStep, int loadMs)
{
    const int N = c.N;
    std::vector<int> na1(N, 0);
    for (int pass = 1; pass <= 2; pass++) {
        CapLogic::Model m{}; CapLogic::Clean cl{};
        static const int32_t kB[3] = {CFG_CAP_BAND_NA, CFG_CAP_BAND_MID_NA, CFG_CAP_BAND_HIGH_NA};
        int top0 = 0; size_t s = 0;
        if (pass == 2) { r.shown.assign(N, 0); r.plain.assign(N, 0); r.gross.assign(N, 0); r.na.assign(N, 0); r.slow.assign(N, 0); }
        m.rest(c.uv[0]);
        if (const char *pre = getenv("CAPRAW_PRE")) {   /* OUT+ before the record: <dir>/pre-<name>.csv, V per 0.1 s */
            const size_t a = c.bin.rfind("raw-"), b = c.bin.rfind(".bin"); double v; bool first = true;
            FILE *p = a != std::string::npos && b > a ? fopen((std::string(pre) + "/pre-" + c.bin.substr(a + 4, b - a - 4) + ".csv").c_str(), "r") : nullptr;
            if (!p) { printf("no history for %s\n", c.bin.c_str()); exit(1); }
            while (fscanf(p, "%lf", &v) == 1) { const int32_t u = (int32_t)lround(v * 1e6); if (first) m.cr.rest(u); first = false; m.cr.step(u, 100000u); }
            fclose(p);
        }
        FILE *rd = pass == 2 && getenv("CAPRAW_READ") ? fopen((c.bin + ".read.csv").c_str(), "w") : nullptr;   /* the 0.1 s readings: t ms, uV, by capacitor alone, by pair, 1 = both good */
        int64_t iq = 0, q0 = 0, qx0 = 0, iq0 = 0; bool good = false;
        for (int i = 0; i < c.offMs && i < N; i++) {
            while (s + 1 < c.steps.size() && i >= c.steps[s + 1].t0) s++;
            const Step &x = c.steps[s];
            const bool source = i >= c.steps[0].t0, moving = source && i >= x.t0 && i < x.mvEnd;
            m.step(nf, c.uv[i], 1000u, source, moving, moving ? CFG_CAP_MOVE_UV : CFG_CAP_STILL_UV, CFG_CAP_TAIL_US, CFG_CAP_LAG_US);
            if (pass == 1) { na1[i] = m.na; continue; }
            int z = c.raw[i];
            if (source) {
                const bool inDwell = !moving && abs(c.uv[i] - x.vLvl) < 30000;
                double sl = 0;   /* own draw per uV around this dwell */
                { const Step *lo = nullptr, *hi = nullptr;
                  for (const Step &o : c.steps) { if (o.weak) continue; if (o.vLvl < x.vLvl - 200000 && (!lo || o.vLvl > lo->vLvl)) lo = &o; if (o.vLvl > x.vLvl + 200000 && (!hi || o.vLvl < hi->vLvl)) hi = &o; }
                  if (lo && hi) sl = (double)(hi->lvl - lo->lvl) / (hi->vLvl - lo->vLvl); }
                if (inDwell) z = x.lvl + (int)lround(sl * (c.uv[i] - x.vLvl));
                else if (s == 0) z = (int)((double)x.lvl * c.uv[i] / (x.vLvl ? x.vLvl : 1));
                else { const Step &p = c.steps[s - 1]; const double k = p.vLvl == x.vLvl ? 1.0 : (double)(c.uv[i] - p.vLvl) / (x.vLvl - p.vLvl);
                       z = p.lvl + (int)lround((k < 0 ? 0 : k > 1 ? 1 : k) * (x.lvl - p.lvl)); }
            }
            const int extra = loadNa != 0 && ((int)s > loadStep || ((int)s == loadStep && i >= x.t0 + loadMs)) ? loadNa : 0;
            const int iNa = c.raw[i] - z + extra, g = c.rng[i];
            const bool have = c.cnt[i] > 0, low = g == 0, mixed = i > 0 && g != c.rng[i - 1] && g != 9 && c.rng[i - 1] != 9;
            const int top = g == 2 ? 2 : g == 1 ? 1 : 0;
            m.pair(iNa, have && source && low && !mixed && !moving, 1000u);
            iq += (int64_t)iNa * 1000;
            static int fromHigh = 0;
            const bool settle = top != 2 && fromHigh != 0;
            fromHigh = top == 2 ? (int)CFG_CAP_RECOVER : (fromHigh != 0 ? fromHigh - 1 : 0);
            if (!source && c.uv[i] > (int)CFG_CAP_EMPTY_UV) cl = {};
            else cl.step(iNa, have, low, mixed || settle || (top == 2 && (m.na > CFG_CAP_HIGH_CHARGE_NA || m.na < -CFG_CAP_HIGH_CHARGE_NA)), moving, m,
                         {kB[top > top0 ? top : top0], CFG_CAP_BAND_PM, CFG_CAP_BAND_ACC_PM, {CFG_CAP_SLACK_NA_V}, CFG_CAP_ARM_NA, -11140 - z, CFG_CAP_QUIET_NA, CFG_CAP_RECOVER}, 1000u);
            top0 = top;
            int allow = 0; for (const int32_t v : cl.slack) allow += v;
            const bool busy = m.tailUs != 0u || allow >= CFG_CAP_QUIET_NA || cl.soak != 0;
            r.plain[i] = iNa - m.na; r.gross[i] = m.up + m.down; r.na[i] = m.na; r.slow[i] = m.slow; r.shown[i] = busy ? cl.na : r.plain[i];
            good = good && have && low && !busy;
            if (i % 100 == 99) {
                if (rd) fprintf(rd, "%d,%d,%d,%d,%d\n", i, c.uv[i], CapLogic::Model::meanNa(iq - iq0 - (m.q - q0), 100000u), m.pairUs >= 100000u + CFG_CAP_PAIR_US ? CapLogic::Model::meanNa(m.fq - qx0, 100000u) : CapLogic::Model::meanNa(iq - iq0 - (m.q - q0), 100000u), good);
                iq0 = iq; q0 = m.q; qx0 = m.fq; good = true;
            }
            if ((int)s == showStep && source && i >= x.t0 - 20 && i < x.t0 + showMs && (i - x.t0 < 80 || (i - x.t0) % showEvery == 0))
                printf("%6d out %8.1f r%d i %8d model %8d gross %7d plain %7d allow %6d soak %6d jit %5d hold %6d base %6d dev %6d shown %7d %s%s%s%s\n", i - x.t0, c.uv[i] / 1000.0, g,
                       iNa, m.na, m.up + m.down, r.plain[i], allow, cl.soak, cl.jit(), cl.hold, cl.hold, cl.drift(), r.shown[i], moving ? "M" : "", m.tailUs ? "T" : "", cl.fine ? "f" : "", busy ? "" : "q");
        }
        if (rd) fclose(rd);
        if (pass == 2) break;
        for (Step &x : c.steps) {
            const int len = x.tEnd - x.t0, w = len / 4 < 2000 ? len / 4 : 2000;
            double a = 0, b = 0; int n = 0;
            for (int i = x.tEnd - w - 2; i < x.tEnd - 2; i++) if (c.rng[i] == 0 && c.cnt[i] >= 300) { a += c.raw[i] - na1[i]; b += c.uv[i]; n++; }
            x.lvl = n ? (int)lround(a / n) : 0; x.vLvl = n ? (int)lround(b / n) : (int)(x.to * 1e6); x.weak = len < 8000;
        }
        for (Step &x : c.steps) {
            if (!x.weak) continue;
            const Step *lo = nullptr, *hi = nullptr; double same = 0; int ns = 0;
            for (const Step &o : c.steps) {
                if (o.weak) continue;
                if (abs(o.vLvl - x.vLvl) <= 60000) { same += o.lvl; ns++; }
                else if (o.vLvl < x.vLvl && (!lo || o.vLvl > lo->vLvl)) lo = &o;
                else if (o.vLvl > x.vLvl && (!hi || o.vLvl < hi->vLvl)) hi = &o;
            }
            if (ns) x.lvl = (int)lround(same / ns);
            else if (lo && hi) x.lvl = lo->lvl + (int)lround((double)(x.vLvl - lo->vLvl) / (hi->vLvl - lo->vLvl) * (hi->lvl - lo->lvl));
        }
    }
}

int main(int argc, char **argv)
{
    if (argc < 4) { printf("capraw <nf0,..,nf16> <soak pm> <cap.bin> [...] [show <step> <ms> [every]] [load <nA> <step> <ms>]\n"); return 2; }
    int16_t nf[CapLogic::kNf] = {};
    { int k = 0; for (char *p = strtok(argv[1], ","); p && k < CapLogic::kNf; p = strtok(nullptr, ",")) nf[k++] = (int16_t)atoi(p);
      if (k != CapLogic::kNf) { printf("nf: %d values, need %d\n", k, (int)CapLogic::kNf); return 2; } }
    if (const char *cr = getenv("CAPRAW_CREEP")) CapLogic::g_creep = (uint8_t)atoi(cr);   /* the creep model: 1 */
    if (const char *st = getenv("CAPRAW_STILL")) CapLogic::g_stillNf = atoi(st);
    if (const char *lf = getenv("CAPRAW_LINFROM")) CapLogic::g_linFrom = (uint8_t)atoi(lf);
    if (const char *lw = getenv("CAPRAW_LIN")) {   /* the plain branches on, with these weights: w0,w1,.. nA per V */
        std::string t = lw; int k = 0; CapLogic::g_lin = 1u;
        for (char *q = strtok(&t[0], ","); q && k < CapLogic::kLin; q = strtok(nullptr, ",")) CapLogic::g_linW[k++] = atoi(q);
    }
    if (const char *hw = getenv("CAPRAW_HYS")) {   /* the turning-point term on; "q0,q1,..;l0,l1,.." replaces its weights */
        CapLogic::g_hys = 1u; CapLogic::g_lin = 1u; std::string t = hw; size_t sc = t.find(';');
        if (sc != std::string::npos) {
            std::string tq = t.substr(0, sc), tl = t.substr(sc + 1); int k = 0;
            for (char *q = strtok(&tq[0], ","); q && k < CapLogic::kLin; q = strtok(nullptr, ",")) CapLogic::g_hysW[k++] = atoi(q);
            k = 0; for (char *q = strtok(&tl[0], ","); q && k < CapLogic::kLin; q = strtok(nullptr, ",")) CapLogic::g_linWh[k++] = atoi(q);
        }
    }
    { const char *c = strchr(argv[2], ','); CapLogic::g_soakPm[0] = atoi(argv[2]); CapLogic::g_soakPm[1] = c ? atoi(c + 1) : CapLogic::g_soakPm[0]; }
    std::vector<Cap> caps; int showStep = -1, showMs = 600, showEvery = 1, loadNa = 0, loadStep = 0, loadMs = 0;
    for (int a = 3; a < argc; a++) {
        if (strcmp(argv[a], "show") == 0 && a + 2 < argc) { showStep = atoi(argv[a + 1]); showMs = atoi(argv[a + 2]); a += 2; if (a + 1 < argc && atoi(argv[a + 1]) > 0) showEvery = atoi(argv[++a]); }
        else if (strcmp(argv[a], "load") == 0 && a + 3 < argc) { loadNa = atoi(argv[a + 1]); loadStep = atoi(argv[a + 2]); loadMs = atoi(argv[a + 3]); a += 3; }
        else { Cap c; c.bin = argv[a]; if (!load(c)) return 1; caps.push_back(c); }
    }
    double allSpike = 0, allEarly = 0, allLate = 0, allShare[32] = {};
    double tW[32] = {}, tS[32] = {}, tSpike = 0; int tN[32] = {}, tSteps = 0;   /* steps between two dwells of 15 s or more: their levels can be trusted */
    for (Cap &c : caps) {
        Run r; run(c, nf, r, showStep, showMs, showEvery, loadNa, loadStep, loadMs);
        if (getenv("CAPRAW_DUMP")) {   /* the model's current per ms beside the record: <cap.bin>.model.csv, 'uV,nA' */
            FILE *d = fopen((c.bin + ".model.csv").c_str(), "w");
            if (d) { for (int i = 0; i < c.N; i++) fprintf(d, "%d,%d,%d\n", c.uv[i], r.na[i], r.slow[i]); fclose(d); }
        }
        if (showStep >= 0) continue;
        printf("%s  soak %d,%d/1000  steps %d\n", c.bin.c_str(), CapLogic::g_soakPm[0], CapLogic::g_soakPm[1], (int)c.steps.size());
        printf("step              spike at ms | from ms:");
        for (int w = 0; w < NW; w++) printf(" %6d", W[w][0]);
        printf("\n");
        for (size_t k = 1; k < c.steps.size(); k++) {
            const Step &x = c.steps[k];
            double before = 0; { int n = 0; const int from = x.t0 - 2020 > c.steps[k - 1].t0 + 300 ? x.t0 - 2020 : c.steps[k - 1].t0 + 300;   /* 2 s: 200 ms alone carry 70 nA of noise at 15 V */
              for (int i = from; i < x.t0 - 20; i++) { before += r.shown[i]; n++; } before /= n ? n : 1; }
            double sp = 0; int at = 0; long long sum = 0;
            int lowFrom = x.mvEnd;   /* MID and HIGH are not calibrated in these files: from where LOW reads again */
            for (int i = x.mvEnd; i < x.t0 + 400 && i < x.tEnd; i++) if (c.rng[i] != 0) lowFrom = i + 1;
            for (int i = lowFrom; i < x.t0 + 1500 && i < x.tEnd; i++) {
                sum += r.shown[i]; if (i >= lowFrom + 100) sum -= r.shown[i - 100];
                if (i >= lowFrom + 99) { const double v = sum / 100.0 - before; if (fabs(v) > fabs(sp)) { sp = v; at = i - x.t0 - 99; } }
            }
            if (fabs(sp) > fabs(allSpike)) allSpike = sp;
            const bool trust = x.tEnd - x.t0 >= 15000 && x.t0 - c.steps[k - 1].t0 >= 15000;
            if (trust) { tSteps++; if (fabs(sp) > fabs(tSpike)) tSpike = sp; }
            printf("%5.2f>%-5.2f%s %8.0f at %4d | shown ", x.from, x.to, x.weak ? "*" : " ", sp, at);
            double ms[32], mp[32], mg[32];
            for (int w = 0; w < NW; w++) {
                double a = 0, b = 0, g = 0; int n = 0;
                for (int i = x.t0 + W[w][0]; i < x.t0 + W[w][1] && i < x.tEnd - 2; i++) { a += r.shown[i]; b += r.plain[i]; g += r.gross[i]; n++; }
                const bool ok = n >= (W[w][1] - W[w][0]) / 2;
                ms[w] = ok ? a / n - before : NAN; mp[w] = ok ? b / n : NAN; mg[w] = ok ? g / n : NAN;
                if (ok) printf(" %+6.0f", ms[w]); else printf("      .");
                if (ok && trust) { tN[w]++; tS[w] += fabs(ms[w]); if (fabs(ms[w]) > tW[w]) tW[w] = fabs(ms[w]); }
                if (ok && W[w][0] >= 1000 && fabs(ms[w]) > fabs(allLate)) allLate = ms[w];
                if (ok && W[w][0] < 1000 && fabs(ms[w]) > fabs(allEarly)) allEarly = ms[w];
                if (ok && !x.weak && mg[w] > 1 && fabs(mp[w] / mg[w]) > allShare[w]) allShare[w] = fabs(mp[w] / mg[w]);
            }
            printf("\n%33s plain ", "");
            for (int w = 0; w < NW; w++) if (!isnan(mp[w])) printf(" %+6.0f", mp[w]); else printf("      .");
            printf("\n%33s share ", "");
            for (int w = 0; w < NW; w++) if (!isnan(mp[w]) && mg[w] > 1) printf(" %+5.0f%%", 100.0 * mp[w] / mg[w]); else printf("      .");
            printf("\n%33s gross ", "");
            for (int w = 0; w < NW; w++) if (!isnan(mg[w])) printf(" %6.0f", mg[w]); else printf("      .");
            printf("\n");
        }
    }
    if (showStep < 0) {
        printf("TRUSTED %d steps: worst 0.1 s spike %.0f nA\n  window from ms:", tSteps, tSpike);
        for (int w = 0; w < NW; w++) if (tN[w]) printf(" %6d", W[w][0]);
        printf("\n  worst shown   :"); for (int w = 0; w < NW; w++) if (tN[w]) printf(" %6.0f", tW[w]);
        printf("\n  mean abs shown:"); for (int w = 0; w < NW; w++) if (tN[w]) printf(" %6.1f", tS[w] / tN[w]);
        printf("\n");
        printf("ALL: worst spike %.0f nA, shown under 1 s %.0f, from 1 s %.0f; worst plain share of gross per window:", allSpike, allEarly, allLate);
        for (int w = 0; w < NW; w++) printf(" %.0f%%", 100.0 * allShare[w]);
        printf("\n");
    }
    return 0;
}
