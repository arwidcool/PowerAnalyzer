# HW-26: ramp start from 0 V in HIGH and AUTO, cold and 0.5 s / 3 s after a fall from 14 V. OUT+ and current traces. K1 open, 100 mA.
import re, time, numpy as np
src = open("noise_table.py", encoding="utf-8").read().split("volts =")[0]; exec(src)
def log():
    o = cmd("log 2048", r"log end", 6)
    a = np.array([(int(i), int(c), int(x)) for i, c, x in re.findall(r"(?m)^[> ]*(\d+)\s+[\d.]+ us\s+IN(\d)\s+(\d+)\s", o)], float)
    v = a[a[:, 1] == 3]; return v[:, 0] * 1.25e-3, v[:, 2] * 2.5 / 65536 * 6.4945
def on():
    cmd("clear"); cmd("vout 0"); cmd("en lmr 1", r"PG_LMR HIGH"); cmd("iset ma 100"); r = cmd("en cos 1", r"LDO on\r?\n|FAIL|refused|off")
    if "LDO on" not in r: raise SystemExit("## LDO not on: " + r)
def up(tag, rng, dly, to=14):
    t0, y0 = log(); s.reset_input_buffer(); s.write(f"vout {to}\r".encode()); t = time.perf_counter()
    while time.perf_counter() - t < dly / 1000: pass
    x, y = log(); f = cmd("faults"); ok = re.search(r"live\s*:\s*none", f) is not None
    print(f"## {tag} {rng} {'ok' if ok else 'OVP TRIP ' + str(re.findall(r'arg (\d+)', f))} rest {y0.mean():.3f} V | " + " ".join(f"{x[j]:.2f}:{y[j]:.2f}" for j in range(0, len(x), 60)), flush=True)
    if not ok: on(); cmd(f"range {rng}")
try:
    cmd("range auto"); on(); cmd("acq start", r"acq running[^\n]*\n")
    for rng in ("high", "auto"):
        cmd(f"range {rng}"); cmd("vout 0"); time.sleep(1); up("cold", rng, 3)
        for rest in (0.5, 3):
            cmd("vout 14"); time.sleep(0.3); cmd("vout 0"); time.sleep(rest); up(f"{rest} s after 14 V", rng, 3)
finally:
    cmd("acq stop", r"stopped"); cmd("vout 0"); time.sleep(0.2); cmd("range auto"); cmd("en cos 0"); cmd("en lmr 0", r"PG_LMR")
    print("##", cmd("faults").replace("\r", "").replace("\n", " "), f"total {time.time()-T0:.1f} s", flush=True)
