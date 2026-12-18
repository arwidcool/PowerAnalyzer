# tailfit.py - the firmware's soak model (CapLogic.h: branches follow u = V + V^2 x 0.0298, up and down weights apart)
# plus a tail bank: branches at 30 s x 3^j with weights W x r^j (a 1/t^n law). Fits the slow weights on the 1 ms records.
# usage: python -u tailfit.py out.txt fit(comma) test(comma) [tmin_s] [free_from_index]
import sys, numpy as np
from scipy.signal import lfilter
R = "D:/pio-build/raw/"
TAU = [0.02, 0.06, 0.2, 0.6, 2.0, 6.0, 12.0]
BANK = [30.0, 90.0, 270.0, 810.0, 2430.0]
NOW = [417, 1551, 414, -677, 554, 620, 453, 405, 850, 590, 60, -103, 982, 600]      # on the board, CRC B12347BD
C = 1e6 / 33554432.0
import os
V0 = float(os.environ.get("V0", "0")); SHAPE = int(os.environ.get("SHAPE", "2"))
if "CC" in os.environ: C = float(os.environ["CC"])
def load(n):
    a = np.genfromtxt(R + f"raw-{n}.bin.ms.csv", delimiter=",", skip_header=1, usecols=(0, 1, 2, 4, 10))
    ev = []
    for l in open(R + f"raw-{n}.bin.ev"):
        f = l.split(None, 3)
        if len(f) >= 4: ev.append((float(f[0]), f[3].strip()))
    return a, ev
def branch(u, tau):
    al = 1.0 - np.exp(-0.001 / tau)
    v = lfilter([al], [1.0, -(1.0 - al)], u, zi=[u[0] * (1.0 - al)])[0]
    d = np.diff(v, prepend=v[0]) / 0.001                     # V/s over this 1 ms step, as the firmware takes it
    if V0 > 0:                                               # saturating: a branch far from OUT+ takes less per volt
        x = u - np.r_[v[0], v[:-1]]
        d = d / (1.0 + (x / V0) ** 2) if SHAPE == 2 else d / (1.0 + np.abs(x) / V0)
    return np.maximum(d, 0.0), np.minimum(d, 0.0)
CACHE = {}
def prep(n, tmin):
    if (n, tmin) in CACHE: return CACHE[(n, tmin)]
    a, ev = load(n)
    fin = np.isfinite(a).all(axis=1)
    idx = np.maximum.accumulate(np.where(fin, np.arange(len(a)), 0)); a = a[idx]
    t = np.arange(len(a)) / 1000.0; v = a[:, 1] / 1000.0; y = a[:, 3]
    ok = fin & (a[:, 4] == 0) & (a[:, 2] == 0)
    on = [e[0] for e in ev if "OUTP ON" in e[1]]; off = [e[0] for e in ev if "OUTP OFF" in e[1]]
    moves = [(e[0], float(e[1].split()[-1])) for e in ev if e[1].lower().split()[-2] in ("vout", "volt")]
    t_on = on[0] if on else 0.0; t_off = off[0] if off else t[-1]
    setv = np.zeros(len(t)); since = np.full(len(t), 1e9)
    for tm, val in moves:
        m = t >= tm; setv[m] = val; since[m] = t[m] - tm
    ok &= (t > t_on + tmin) & (t < t_off - 0.05) & (since >= tmin)
    u = v + C * v * v
    al = 1000.0 / 8192.0
    vf = lfilter([al], [1.0, -(1.0 - al)], v, zi=[v[0] * (1.0 - al)])[0]
    still = 40000.0 * np.diff(vf, prepend=vf[0]) / 0.001
    y = y - still
    cols = []
    for tau in TAU: cols += list(branch(u, tau))
    bk = [branch(u, tau) for tau in BANK]
    nb = len(t) // 100
    def b(x): return x[:nb * 100].reshape(nb, 100, *x.shape[1:]).mean(axis=1)
    okb = b(ok.astype(float)) > 0.999
    d = dict(t=b(t)[okb], y=b(y)[okb], D=b(np.stack(cols, axis=1))[okb], Bu=b(np.stack([x[0] for x in bk], axis=1))[okb],
             Bd=b(np.stack([x[1] for x in bk], axis=1))[okb], setv=b(setv)[okb], since=b(since)[okb], n=n)
    CACHE[(n, tmin)] = d
    return d
WIN = [(1, 2), (2, 5), (5, 10), (10, 20), (20, 30), (30, 45), (45, 60)]
def segs(d):
    s = np.flatnonzero((np.diff(d["since"]) < 0) | (np.diff(d["setv"]) != 0)) + 1
    return zip(np.r_[0, s], np.r_[s, len(d["y"])])
SYM = len(sys.argv) > 6 and sys.argv[6] == "sym"
BW = float(sys.argv[8]) if len(sys.argv) > 8 else 0.0     # over 0: the bank's weight is held
def fit(ds, r, free, fixed):
    # unknowns: free branch weights (up, down), bank W up, W down, one level per segment
    X = []; Y = []; nl = sum(len(list(segs(d))) for d in ds); j = 0
    for d in ds:
        rr = r ** np.arange(len(BANK))
        A = np.hstack([d["D"][:, free], (d["Bu"] @ rr)[:, None], (d["Bd"] @ rr)[:, None]])
        if SYM:
            F = d["D"][:, free]
            A = np.hstack([F[:, 0::2] + F[:, 1::2], ((d["Bu"] + d["Bd"]) @ rr)[:, None]])
        L = np.zeros((len(d["y"]), nl))
        for s0, s1 in segs(d):
            L[s0:s1, j] = 1.0; j += 1
        yy = d["y"] - d["D"] @ fixed
        if BW > 0:
            yy = yy - ((d["Bu"] + d["Bd"]) @ rr) * BW
            A = A[:, :-1] if SYM else A[:, :-2]
        X.append(np.hstack([A, L])); Y.append(yy)
    X = np.vstack(X); Y = np.concatenate(Y)
    w, *_ = np.linalg.lstsq(X, Y, rcond=None)
    rms = np.sqrt(np.mean((Y - X @ w) ** 2))
    k = X.shape[1] - nl
    if BW > 0:
        w = np.r_[np.repeat(w[:k], 2) if SYM else w[:k], BW, BW, w[k:]]
    elif SYM:
        w = np.r_[np.repeat(w[:k - 1], 2), w[k - 1], w[k - 1], w[k:]]
    return w, rms
def report(P, name, ds, r, nfall, wu, wd):
    P(f"-- {name}: residual nA in windows after each move, against the mean of the last 5 s of the dwell")
    worst = {}
    for d in ds:
        rr = r ** np.arange(len(BANK))
        res = d["y"] - d["D"] @ nfall - (d["Bu"] @ rr) * wu - (d["Bd"] @ rr) * wd
        for s0, s1 in segs(d):
            x = res[s0:s1]; si = d["since"][s0:s1]; sv = d["setv"][s0]
            if len(x) < 30: continue
            base = np.mean(x[-50:]); row = []
            for a, bb in WIN:
                m = (si >= a) & (si < bb) & (np.arange(len(x)) < len(x) - 50)
                if m.sum() >= 5:
                    q = np.mean(x[m]) - base; row.append(f"{q:+6.0f}"); worst[(a, bb)] = max(worst.get((a, bb), 0), abs(q))
                else: row.append("     .")
            P(f"   raw-{d['n']} {sv:5.2f} V {si[-1]:4.0f} s: " + " ".join(row))
    P("   worst " + " ".join(f"{a}-{bb}s:{worst.get((a, bb), 0):.0f}" for a, bb in WIN))
def main():
    out = open(sys.argv[1], "w")
    def P(s): print(s, flush=True); out.write(s + "\n"); out.flush()
    fitn = sys.argv[2].split(","); testn = [x for x in sys.argv[3].split(",") if x not in ("", "-")]
    tmin = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
    f0 = int(sys.argv[5]) if len(sys.argv) > 5 else 4           # first free column (4 = the 200 ms branch, up)
    dsf = [prep(n, tmin) for n in fitn]; dst = [prep(n, tmin) for n in testn]
    P(f"fit {fitn} test {testn} from {tmin} s after each move; branches {TAU} s, bank {BANK} s; free from column {f0}")
    report(P, "table on the board, no tail bank (fit files)", dsf, 1.0, np.array(NOW, float), 0.0, 0.0)
    if dst: report(P, "table on the board, no tail bank (test files)", dst, 1.0, np.array(NOW, float), 0.0, 0.0)
    if "EVAL" in os.environ:                        # EVAL="nf0,..,nf13;bankup,bankdown;..." : only score these tables
        for e in os.environ["EVAL"].split(";;"):
            t, bk = e.split(";"); nfv = np.array([float(x) for x in t.split(",")]); bu, bd = [float(x) for x in bk.split(",")]
            P(f"== table {t} bank {bk}")
            report(P, "fit files", dsf, 3.0 ** -0.1, nfv, bu, bd)
            if dst: report(P, "test files", dst, 3.0 ** -0.1, nfv, bu, bd)
        return
    free = list(range(f0, 14)); best = None
    if "FREE" in os.environ: free = [int(x) for x in os.environ["FREE"].split(",")]
    if "BASE" in os.environ: NOW[:] = [int(x) for x in os.environ["BASE"].split(",")]
    for n in ((float(sys.argv[7]),) if len(sys.argv) > 7 and float(sys.argv[7]) > 0 else (0.9, 1.0, 1.1, 1.2, 1.3)):
        r = 3.0 ** (1.0 - n)
        fixed = np.array(NOW, float); fixed[free] = 0.0
        w, rms = fit(dsf, r, free, fixed)
        P(f"n {n:.2f} r {r:.3f}: rms {rms:6.2f} nA  free " + " ".join(f"{x:.0f}" for x in w[:len(free)]) + f"  bank up {w[len(free)]:.0f} down {w[len(free) + 1]:.0f}")
        if best is None or rms < best[0]: best = (rms, n, r, w, fixed)
    rms, n, r, w, fixed = best
    nf = fixed.copy(); nf[free] = w[:len(free)]
    P(f"== best n {n:.2f} r {r:.3f} rms {rms:.2f}: nf " + ",".join(f"{x:.0f}" for x in nf) + f" bank {w[len(free)]:.0f},{w[len(free) + 1]:.0f}")
    report(P, "fitted (fit files)", dsf, r, nf, w[len(free)], w[len(free) + 1])
    if dst: report(P, "fitted (test files)", dst, r, nf, w[len(free)], w[len(free) + 1])
main()
