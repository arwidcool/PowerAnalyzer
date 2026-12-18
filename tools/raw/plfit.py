# plfit.py - soak model on the 1 ms records (raw-N.bin.ms.csv + .ev): a bank of exponentials following u = V + c V^2,
# weights free or tied to a power law (current after a step ~ t^-n). Light: numpy + scipy.lfilter only.
# usage: python -u plfit.py out.txt fitfiles(comma) testfiles(comma) [tmin_s]
import sys, numpy as np
from scipy.signal import lfilter
R = "D:/pio-build/raw/"
def load(n):
    a = np.genfromtxt(R + f"raw-{n}.bin.ms.csv", delimiter=",", skip_header=1, usecols=(0, 1, 2, 4, 10))
    ev = []
    for l in open(R + f"raw-{n}.bin.ev"):
        f = l.split(None, 3)
        if len(f) >= 4: ev.append((float(f[0]), f[3].strip()))
    return a, ev
def prep(n, taus, c, tmin):
    a, ev = load(n)
    fin = np.isfinite(a).all(axis=1)
    idx = np.maximum.accumulate(np.where(fin, np.arange(len(a)), 0))      # a row with a hole takes the last whole one
    a = a[idx]
    t = np.arange(len(a)) / 1000.0; v = a[:, 1] / 1000.0; y = a[:, 3]
    ok = fin & (a[:, 4] == 0) & (a[:, 2] == 0)
    on = [e[0] for e in ev if "OUTP ON" in e[1]]; off = [e[0] for e in ev if "OUTP OFF" in e[1]]
    moves = [(e[0], float(e[1].split()[-1])) for e in ev if e[1].lower().startswith(("vout", "volt"))]
    t_on = on[0] if on else 0.0; t_off = off[0] if off else t[-1]
    setv = np.zeros(len(t)); since = np.full(len(t), 1e9); last = np.zeros(len(t))
    for tm, val in moves:
        m = t >= tm; setv[m] = val; since[m] = t[m] - tm
    ok &= (t > t_on + tmin) & (t < t_off - 0.05) & (since >= tmin)
    u = v + c * v * v
    D = np.empty((len(t), len(taus)))
    for k, tau in enumerate(taus):
        al = 1.0 - np.exp(-0.001 / tau)
        vk = lfilter([al], [1.0, -(1.0 - al)], u, zi=[u[0] * (1.0 - al)])[0]
        D[:, k] = np.gradient(vk, 0.001)          # V/s: x nF = nA
    nb = len(t) // 100                              # 100 ms bins
    def b(x): return x[:nb * 100].reshape(nb, 100, *x.shape[1:]).mean(axis=1)
    okb = b(ok.astype(float)) > 0.999
    return dict(t=b(t)[okb], y=b(y)[okb], D=b(D)[okb], setv=b(setv)[okb], since=b(since)[okb], n=n)
def design(ds, cols):
    lv = sorted({(d["n"], s) for d in ds for s in np.unique(np.round(d["setv"], 3))})
    X = []; Y = []
    for d in ds:
        L = np.zeros((len(d["y"]), len(lv)))
        for j, (n, s) in enumerate(lv):
            if n == d["n"]: L[:, j] = np.abs(d["setv"] - s) < 1e-3
        X.append(np.hstack([cols(d), L])); Y.append(d["y"])
    return np.vstack(X), np.concatenate(Y), lv
WIN = [(1, 2), (2, 5), (5, 10), (10, 20), (20, 30), (30, 45), (45, 60)]
def report(P, name, ds, cols, w, lvmap):
    P(f"-- {name}")
    worst = {}
    for d in ds:
        pred = cols(d) @ w
        res = d["y"] - pred
        segs = np.flatnonzero(np.diff(d["since"]) < 0) + 1
        for s0, s1 in zip(np.r_[0, segs], np.r_[segs, len(res)]):
            r = res[s0:s1]; si = d["since"][s0:s1]; sv = d["setv"][s0]
            if len(r) < 30: continue
            base = lvmap.get((d["n"], round(float(sv), 3)))
            if base is None: base = np.mean(r[-50:])     # test file: level = end of the dwell
            row = []
            for a, bb in WIN:
                m = (si >= a) & (si < bb)
                if m.sum() >= 5:
                    x = np.mean(r[m]) - base; row.append(f"{x:+7.0f}"); worst[(a, bb)] = max(worst.get((a, bb), 0), abs(x))
                else: row.append("      .")
            P(f"   raw-{d['n']} {sv:5.2f} V {si[-1]:5.0f} s: " + " ".join(row))
    P("   worst |res| per window " + " ".join(f"{a}-{bb}s:{worst.get((a, bb), 0):.0f}" for a, bb in WIN))
def main():
    out = open(sys.argv[1], "w")
    def P(s): print(s, flush=True); out.write(s + "\n"); out.flush()
    fit = sys.argv[2].split(","); test = [x for x in sys.argv[3].split(",") if x and x != "-"]
    tmin = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
    T8 = [0.2, 0.6, 2, 6, 12, 30]
    T11 = [0.2, 0.6, 2, 6, 20, 60, 200, 600, 2000]
    P(f"fit on {fit}, test on {test}, data from {tmin} s after each move, 100 ms bins, residual nA against the plateau level")
    for c in (0.0298,):
        for name, taus in (("firmware taus to 30 s, free", T8), ("taus to 2000 s, free", T11)):
            dsf = [prep(n, taus, c, tmin) for n in fit]; dst = [prep(n, taus, c, tmin) for n in test]
            cols = lambda d: d["D"]
            X, Y, lv = design(dsf, cols)
            w, *_ = np.linalg.lstsq(X, Y, rcond=None)
            nk = len(taus); lvmap = {k: w[nk + j] for j, k in enumerate(lv)}
            P(f"== {name}, c {c}: nF " + " ".join(f"{t}s:{x:.0f}" for t, x in zip(taus, w[:nk])))
            report(P, "fit files", dsf, cols, w[:nk], lvmap)
            if dst: report(P, "test files (level = end of dwell)", dst, cols, w[:nk], {})
    taus = T11
    for c in (0.0, 0.0298, 0.06):
        dsf = [prep(n, taus, c, tmin) for n in fit]; dst = [prep(n, taus, c, tmin) for n in test]
        best = None
        for n in np.arange(0.90, 1.36, 0.05):
            wt = np.array(taus) ** (1.0 - n)
            cols = (lambda wt: (lambda d: (d["D"] @ wt)[:, None]))(wt)
            X, Y, lv = design(dsf, cols)
            w, *_ = np.linalg.lstsq(X, Y, rcond=None)
            rms = np.sqrt(np.mean((Y - X @ w) ** 2))
            if best is None or rms < best[0]: best = (rms, n, w, lv, cols, wt)
        rms, n, w, lv, cols, wt = best
        lvmap = {k: w[1 + j] for j, k in enumerate(lv)}
        P(f"== power law, taus to 2000 s, c {c}: n {n:.2f}, rms {rms:.1f} nA, nF " + " ".join(f"{t}s:{w[0] * x:.0f}" for t, x in zip(taus, wt)))
        report(P, "fit files", dsf, cols, w[:1], lvmap)
        if dst: report(P, "test files (level = end of dwell)", dst, cols, w[:1], {})
main()
