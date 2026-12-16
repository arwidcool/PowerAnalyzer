# HW-26: spectrum of settled LOW noise from raw logs (400 Hz bins), 1, 5, 15 V. K1 open.
import re, time, numpy as np
src = open("noise_table.py", encoding="utf-8").read().split("volts =")[0]; exec(src)
raw = open("low_spec_c43_raw.txt", "w")
try:
    cmd("clear"); cmd("vout 0"); cmd("range auto"); cmd("en lmr 1", r"PG_LMR HIGH"); cmd("iset ma 100")
    if "PASS, LDO on" not in cmd("en cos 1", r"LDO on\r?\n|FAIL|refused|off"): raise SystemExit("## LDO not on")
    cmd("acq start", r"acq running[^\n]*\n")
    for u in (1, 5, 15):
        cmd("range high"); cmd(f"vout {u}"); time.sleep(0.2); cmd("range low"); time.sleep(2.5); P = []
        for k in range(5):
            o = cmd("log 2048", r"\n> $", 6); raw.write(f"=== {u} V {k}\n" + o); raw.flush()
            x = np.array([int(c) for c in re.findall(r"IN0\s+(\d+)\s", o)], float)[:1000] * 2.5 / 65536 / 4000 * 1e9
            if len(x) < 1000: print("## short log", len(x), o[:200], flush=True); continue
            t = np.arange(1000); x = x - x.mean(); P.append(np.abs(np.fft.rfft(x)) ** 2 * 2 / 1e6)
            print(f"## {u} V log {k} rms {x.std():.0f} nA; 2.5 ms trace, 100 us means: " + " ".join(f"{v:.0f}" for v in x.reshape(25, 40).mean(1)), flush=True)
        if P:
            p = np.mean(P, 0); f = np.fft.rfftfreq(1000, 2.5e-6)
            print(f"## {u} V nA rms by band: " + "  ".join(f"{a/1000:g}-{b/1000:g}k:{np.sqrt(p[(f>=a)&(f<b)].sum()):.0f}" for a, b in ((300,700),(700,1500),(1500,3100),(3100,6300),(6300,12600),(12600,25000),(25000,50000),(50000,100000),(100000,201000))), flush=True)
            j = np.argsort(p[1:])[::-1][:6] + 1; print("## top lines: " + "  ".join(f"{f[i]/1000:.1f}k:{np.sqrt(p[i]):.0f}" for i in j), flush=True)
finally:
    cmd("acq stop", r"stopped"); cmd("vout 0"); time.sleep(0.2); cmd("range auto"); cmd("en cos 0"); cmd("en lmr 0", r"PG_LMR LOW"); print(f"## total {time.time()-T0:.1f} s", flush=True)
