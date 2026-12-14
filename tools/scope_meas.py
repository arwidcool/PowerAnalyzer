"""scope_meas.py out.png [timebase_s] [expected_V] [ac] [x1|x10] - Rigol DHO804 CH1 capture that scales ITSELF to the signal.

Every capture: find the trace on a wide view, then fit V/div and offset around the measured signal, read the
offset back (the scope clamps it per V/div), widen until it fits, re-check, screenshot. Never set CH1 scale or
offset by hand: the hook tools/scope_guard.py refuses it. Light glue, SCPI on 192.168.0.130:5555.
"""
import socket, sys, time

SEQ = [0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10]
BAD = 9e37

s = socket.create_connection(("192.168.0.130", 5555), timeout=5)


def w(c):
    s.sendall((c + "\n").encode())


def q(c):
    w(c)
    d = b""
    while not d.endswith(b"\n"):
        d += s.recv(4096)
    return d.decode().strip()


def meas():
    r = {}
    for k in ("VMAX", "VMIN", "VPP", "VAVG", "FREQ"):
        try:
            r[k] = float(q(f":MEAS:ITEM? {k},CHAN1"))
        except Exception:
            r[k] = BAD
    if LO is not None and r["VMAX"] < BAD and r["VMIN"] < BAD:
        # lo=<V>: keep this level on screen too, for a step that is about to happen
        r["VMIN"] = min(r["VMIN"], LO)
        r["VPP"] = r["VMAX"] - r["VMIN"]
    return r


def shot(fn):
    w(":DISP:DATA? PNG")
    d = b""
    while True:
        c = s.recv(65536)
        if not c:
            break
        d += c
        if len(d) > 2:
            n = int(d[1:2])
            if len(d) >= 2 + n and len(d) >= 2 + n + int(d[2:2 + n]):
                break
    n = int(d[1:2])
    open(fn, "wb").write(d[2 + n:2 + n + int(d[2:2 + n])])


def fit(i, mid):
    """Set scale SEQ[i] and offset -mid; widen until the scope accepts the offset. Returns the index used."""
    while i < len(SEQ):
        w(f":CHAN1:SCAL {SEQ[i]}")
        w(f":CHAN1:OFFS {-mid}")
        time.sleep(0.2)
        if abs(float(q(":CHAN1:OFFS?")) + mid) < max(0.01, 0.02 * abs(mid)):
            return i
        i += 1
    raise SystemExit("scope: cannot centre the trace at any V/div")


LO = next((float(a[3:]) for a in sys.argv[1:] if a.startswith("lo=")), None)
flags = {a for a in sys.argv[1:] if a in ("ac", "x1", "x10") or a.startswith("lo=")}
args = [a for a in sys.argv[1:] if a not in flags]
sys.argv = [sys.argv[0]] + args
out = sys.argv[1]
tb = float(sys.argv[2]) if len(sys.argv) > 2 else 0.002
# ac: AC coupling, ripple around 0 V at fine V/div. x1 / x10: probe ratio set on the scope to match the probe switch.
if "ac" in flags:
    sys.argv = sys.argv[:2] + [sys.argv[2] if len(sys.argv) > 2 else "0.002", "0"]
if "x1" in flags:
    w(":CHAN1:PROB 1")
if "x10" in flags:
    w(":CHAN1:PROB 10")
if flags & {"x1", "x10"}:
    time.sleep(0.5)
for c in (":RUN", ":ACQ:MDEP 25M", ":TRIG:SWE AUTO", ":CHAN1:DISP ON", ":CHAN1:COUP " + ("AC" if "ac" in flags else "DC"),
          ":TIM:OFFS 0", f":TIM:SCAL {tb}",
          ":TRIG:EDGE:SOUR CHAN1", ":MEAS:ITEM VMAX,CHAN1", ":MEAS:ITEM VMIN,CHAN1", ":MEAS:ITEM VPP,CHAN1",
          ":MEAS:ITEM VAVG,CHAN1", ":MEAS:ITEM FREQ,CHAN1"):
    w(c)

# 1. find the trace. With the expected volts given (3rd argument: the vout just set), start at 0.5 V/div around it,
#    so the screen does not sweep through a wide range while the owner watches. Else 5 V/div shows -10..30 V.
exp = float(sys.argv[3]) if len(sys.argv) > 3 else None
m = {"VAVG": BAD}
if exp is not None:
    fit(5, exp)
    w(f":TRIG:EDGE:LEV {exp}")
    time.sleep(1.5)
    m = meas()
    if not (m["VMAX"] < BAD and m["VMIN"] < BAD):
        m = {"VAVG": BAD}
if m["VAVG"] >= BAD:
    fit(SEQ.index(5), 10)  # reads the offset back: a probe-ratio change leaves the old offset x10 behind
    w(":TRIG:EDGE:LEV 10")
    time.sleep(1.5)
    m = meas()
if m["VAVG"] >= BAD:
    raise SystemExit("scope: no trace on CH1 at 5 V/div")

# 2. fit: span about 60 % of the 8 divisions, never under 10 mV/div; re-check after each fit
for _ in range(6):
    mid = (m["VMAX"] + m["VMIN"]) / 2 if m["VMAX"] < BAD and m["VMIN"] < BAD else m["VAVG"]
    span = max(m["VPP"] if m["VPP"] < BAD else 0.0, 0.03)
    req = next((k for k, v in enumerate(SEQ) if v * 8 * 0.6 >= span), len(SEQ) - 1)
    i = fit(req, mid)  # may be wider than req: the scope limits the offset at fine V/div
    w(f":TRIG:EDGE:LEV {mid}")
    time.sleep(2.0)
    m2 = meas()
    on = m2["VMAX"] < BAD and m2["VMIN"] < BAD
    inside = on and m2["VMAX"] <= mid + 3.8 * SEQ[i] and m2["VMIN"] >= mid - 3.8 * SEQ[i]
    mid2 = (m2["VMAX"] + m2["VMIN"]) / 2 if on else mid
    span2 = max(m2["VPP"] if on and m2["VPP"] < BAD else 0.0, 0.03)
    i2 = next((k for k, v in enumerate(SEQ) if v * 8 * 0.6 >= span2), len(SEQ) - 1)
    if inside and i2 == req and abs(mid2 - mid) < 0.5 * SEQ[i]:
        m = m2
        break
    m = m2 if on else m
else:
    raise SystemExit("scope: trace would not fit the screen")

print(f"CH1 {SEQ[i]} V/div offset {-mid:.3f} V | VAVG {m['VAVG']:.4f} V  VMAX {m['VMAX']:.4f} V  "
      f"VMIN {m['VMIN']:.4f} V  VPP {m['VPP'] * 1000:.1f} mV  FREQ "
      + (f"{m['FREQ']:.1f} Hz" if m["FREQ"] < BAD else "none"))
shot(out)
print("ok", out)
