# HW-26: real capacitance on OUT+ against voltage: C = I / (dV/dt) on the ramp, HIGH range, K1 open, limit 100 mA; last: ramp start at a 1 A limit (OVP trip).
import re, time, numpy as np
src = open("noise_table.py", encoding="utf-8").read().split("volts =")[0]; exec(src)
pts = []
try:
    cmd("clear"); cmd("vout 0"); cmd("range auto"); cmd("en lmr 1", r"PG_LMR HIGH"); cmd("iset ma 100")
    if "PASS, LDO on" not in cmd("en cos 1", r"LDO on\r?\n|FAIL|refused|off"): raise SystemExit("## LDO not on")
    cmd("acq start", r"acq running[^\n]*\n"); cmd("range high"); time.sleep(0.3)
    def chk(w):
        f = cmd("faults"); live = re.search(r"live\s*:\s*(.*)", f).group(1).strip()
        if live != "none": raise SystemExit(f"## fault after {w}: " + f.replace("\r", "").replace("\n", " "))
    def log():
        o = cmd("log 2048", r"log end", 6)
        d = [(int(i), int(c), int(x)) for i, c, x in re.findall(r"(?m)^[> ]*(\d+)\s+[\d.]+ us\s+IN(\d)\s+(\d+)\s", o)]
        a = np.array(d, float); return a[a[:, 1] == 2], a[a[:, 1] == 3]
    z = []
    for u in (0, 14):
        cmd(f"vout {u}"); time.sleep(0.5); chk(f"vout {u}, 0.5 s"); z.append((u, log()[0][:, 2].mean()))
    print("## zero codes", z, flush=True); cmd("vout 0"); time.sleep(0.5); chk("vout 0 from 14 V")
    for dly in (3, 7, 11, 15, 20, 26, 32):
        s.reset_input_buffer(); s.write(b"vout 14\r"); t = time.perf_counter()
        while time.perf_counter() - t < dly / 1000: pass
        i, v = log(); chk(f"ramp, {dly} ms"); print(f"## ramp {dly} ms: OUT+ {v[0,2]*2.5/65536*6.4945:.2f} to {v[-1,2]*2.5/65536*6.4945:.2f} V", flush=True); t3 = v[:, 0] * 1.25e-6; y = v[:, 2] * 2.5 / 65536 * 6.4945
        for k in range(4):
            lo, hi = k * 512, (k + 1) * 512; m = (v[:, 0] >= lo) & (v[:, 0] < hi); n = (i[:, 0] >= lo) & (i[:, 0] < hi)
            if not m.any() or not n.any(): continue
            sl = np.polyfit(t3[m], y[m], 1)[0]; vm = y[m].mean(); z0 = np.interp(vm, [p[0] for p in z], [p[1] for p in z])
            cur = (i[n, 2].mean() - z0) * 2.5 / 65536 / 0.4
            if sl > 300: pts.append((vm, cur / sl)); print(f"## {vm:6.2f} V  slope {sl:6.0f} V/s  I {cur*1000:6.1f} mA  C {cur/sl*1e6:5.1f} uF", flush=True)
        time.sleep(0.2); cmd("vout 0"); time.sleep(0.4)
    cmd("iset ma 1000")
    for k in range(2):
        s.reset_input_buffer(); s.write(b"vout 14\r"); t = time.perf_counter()
        while time.perf_counter() - t < 0.0025: pass
        i, v = log(); y = v[:, 2] * 2.5 / 65536 * 6.4945; c = (i[:, 2] - z[0][1]) * 2.5 / 65536 / 0.4 * 1000
        print(f"## 1 A limit, start {k}: t ms:OUT+ V", " ".join(f"{v[j,0]*1.25e-3:.2f}:{y[j]:.2f}" for j in range(0, len(v), 48)), flush=True)
        print("## I mA", " ".join(f"{i[j,0]*1.25e-3:.2f}:{c[j:j+20].mean():.0f}" for j in range(0, len(i), 48)), flush=True)
        chk("1 A start"); cmd("vout 0"); time.sleep(0.5)
finally:
    cmd("acq stop", r"stopped"); cmd("vout 0"); time.sleep(0.2); cmd("range auto"); cmd("iset ma 100"); cmd("en cos 0"); cmd("en lmr 0", r"PG_LMR")
    print("##", cmd("faults").replace("\r", "").replace("\n", " "), f"total {time.time()-T0:.1f} s", flush=True)
