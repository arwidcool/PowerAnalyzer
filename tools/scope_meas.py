"""scope_meas.py out.png [timebase_s] [expected_V] [ac] [x1|x10] - Rigol DHO804 CH1 capture that scales ITSELF to the signal.

Every capture: find the trace on a wide view, then fit V/div and offset around the measured signal, read the
offset back (the scope clamps it per V/div), widen until it fits, re-check, screenshot. Set SCOPE_IP to
the address of the scope. SCPI on port 5555.
"""
import math, os, socket, sys, time

SEQ = [0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10]
BAD = 9e37

def scope_ip():
    """SCOPE_IP, or the one line in scope_ip.txt beside this script (not in the repository)."""
    f = os.path.join(os.path.dirname(os.path.abspath(__file__)), "scope_ip.txt")
    ip = os.environ.get("SCOPE_IP") or (open(f).read().strip() if os.path.exists(f) else "")
    return ip or sys.exit("Set SCOPE_IP to the address of the scope.")


s = socket.create_connection((scope_ip(), 5555), timeout=5)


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
    for k in ("VMAX", "VMIN", "VPP", "VAVG", "FREQ", "VRMS"):
        try:
            r[k] = float(q(f":MEAS:ITEM? {k},CHAN1"))
        except Exception:
            r[k] = BAD
    if LO is not None and r["VMAX"] < BAD and r["VMIN"] < BAD:
        # lo=<V>: keep this level on screen too, for a step that is about to happen
        if SLOPE == "POS": r["VMAX"] = max(r["VMAX"], LO)  # rise: keep the level above on screen
        else: r["VMIN"] = min(r["VMIN"], LO)
        r["VPP"] = r["VMAX"] - r["VMIN"]
    return r


def block():
    """Read one IEEE 488.2 #N block (after a query was written)."""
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
    end = 2 + n + int(d[2:2 + n])
    if len(d) == end:
        s.recv(1)  # the newline after the block, so the next query starts clean
    return d[2 + n:end]


def wave_rms():
    """AC rms (standard deviation) of the CH1 screen waveform, volts. The scope's own VRMS item is unusable at
    1 mV/div: it reads below |VAVG| (12-15), so the rms is computed here from the screen points."""
    for c in (":WAV:SOUR CHAN1", ":WAV:MODE NORM", ":WAV:FORM BYTE"):
        w(c)
    pre = q(":WAV:PRE?").split(",")
    yinc, yorg, yref = float(pre[7]), float(pre[8]), float(pre[9])
    w(":WAV:DATA?")
    raw = block()
    v = [(b - yorg - yref) * yinc for b in raw]
    if len(v) < 10:
        return BAD
    mu = sum(v) / len(v)
    return math.sqrt(sum((x - mu) ** 2 for x in v) / (len(v) - 1))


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


if "offtest" in sys.argv[1:]:
    # which V/div accept a given offset (offtest=<V>): set each scale, ask for the offset, read back what was kept
    v = next((float(a[8:]) for a in sys.argv[1:] if a.startswith("offtest=")), 15.0)
    print("probe", q(":CHAN1:PROB?"), "coupling", q(":CHAN1:COUP?"), flush=True)
    for sc in SEQ:
        w(f":CHAN1:SCAL {sc}")
        w(f":CHAN1:OFFS {-v}")
        time.sleep(0.3)
        print(f"{sc} V/div: scale {float(q(':CHAN1:SCAL?'))}  offset {float(q(':CHAN1:OFFS?'))}", flush=True)
    for cmd in (":CHAN1:BIAS", ":CHAN1:BIASvoltage"):
        try:
            print(cmd, "now", q(cmd + "?"), flush=True)
            w(f":CHAN1:SCAL 0.05")
            w(f"{cmd} {v}")
            time.sleep(0.3)
            w(f":CHAN1:OFFS 0")
            time.sleep(0.3)
            print(cmd, "set", v, "-> reads", q(cmd + "?"), "| 0.05 V/div offset", q(":CHAN1:OFFS?"),
                  "| err", q(":SYST:ERR?"), flush=True)
            break
        except Exception as e:
            print(cmd, "no reply", e, flush=True)
    raise SystemExit(0)
if "state" in sys.argv[1:]:
    # read-only: print what the scope is set to, change nothing
    for c in (":CHAN1:DISP?", ":CHAN1:COUP?", ":CHAN1:PROB?", ":CHAN1:SCAL?", ":CHAN1:OFFS?", ":CHAN1:BWL?",
              ":CHAN1:INV?", ":TIM:SCAL?", ":TIM:OFFS?", ":TRIG:MODE?", ":TRIG:SWE?", ":TRIG:STAT?",
              ":TRIG:COUP?", ":TRIG:HOLD?", ":TRIG:NREJ?", ":TRIG:EDGE:SOUR?", ":TRIG:EDGE:SLOP?",
              ":TRIG:EDGE:LEV?", ":ACQ:TYPE?", ":ACQ:MDEP?"):
        try:
            print(c, q(c), flush=True)
        except Exception as e:
            print(c, "no reply", e, flush=True)
    if len(sys.argv) > 2 and sys.argv[2].endswith(".png"):
        shot(sys.argv[2])  # state <out.png>: screenshot as it is, nothing changed
        print("ok", sys.argv[2], flush=True)
    raise SystemExit(0)
LO = next((float(a[3:]) for a in sys.argv[1:] if a.startswith("lo=")), None)
# single=<V>: after the fit, arm one falling-edge capture at that level, print "armed", wait for it (wait=<s>, 20 s)
SINGLE = next((float(a[7:]) for a in sys.argv[1:] if a.startswith("single=")), None)
WAIT = next((float(a[5:]) for a in sys.argv[1:] if a.startswith("wait=")), 20.0)
# tc=<DC|AC|LFR|HFR>: trigger coupling for the single shot (HFR ignores switching spikes), DC by default
GRAB = "grab" in sys.argv[1:]
# avg=<N>: after the fit, average N triggered captures (random pickup cancels, ripple locked to the trigger stays), then back to normal
AVG = next((int(a[4:]) for a in sys.argv[1:] if a.startswith("avg=")), None)
SLOPE = "POS" if "rise" in sys.argv[1:] else "NEG"  # rise: single shot on a rising edge
TC = next((a[3:].upper() for a in sys.argv[1:] if a.startswith("tc=")), "DC")
flags = {a for a in sys.argv[1:] if a in ("ac", "x1", "x10", "bw20") or a.startswith(("lo=", "single=", "wait=", "tc=", "avg=")) or a in ("grab", "rise")}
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
# x1 (ripple): finer scales down to 1 mV/div and a 3 mV span floor
if "x1" in flags:
    SEQ[:0] = [0.001, 0.002, 0.005]
FLOOR = 0.003 if "x1" in flags else 0.03
if flags & {"x1", "x10"}:
    time.sleep(0.5)
# bw20: 20 MHz bandwidth limit (ripple standard); without it the limit is turned off
w(":CHAN1:BWL " + ("20M" if "bw20" in flags else "OFF"))
for c in (":RUN", ":ACQ:MDEP 25M", ":TRIG:SWE AUTO", ":RUN", ":CHAN1:DISP ON", ":CHAN1:COUP " + ("AC" if "ac" in flags else "DC"),
          ":TIM:OFFS 0", f":TIM:SCAL {tb}",
          ":TRIG:EDGE:SOUR CHAN1", ":MEAS:ITEM VMAX,CHAN1", ":MEAS:ITEM VMIN,CHAN1", ":MEAS:ITEM VPP,CHAN1",
          ":MEAS:ITEM VAVG,CHAN1", ":MEAS:ITEM FREQ,CHAN1", ":MEAS:ITEM VRMS,CHAN1"):
    w(c)

# 1. find the trace. With the expected volts given (3rd argument: the vout just set), start at 0.5 V/div around it,
#    so the screen does not sweep through a wide range while the owner watches. Else 5 V/div shows -10..30 V.
exp = float(sys.argv[3]) if len(sys.argv) > 3 else None
m = {"VAVG": BAD}
if exp is not None:
    fit(SEQ.index(0.5), exp)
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
    span = max(m["VPP"] if m["VPP"] < BAD else 0.0, FLOOR)
    req = next((k for k, v in enumerate(SEQ) if v * 8 * 0.6 >= span), len(SEQ) - 1)
    i = fit(req, mid)  # may be wider than req: the scope limits the offset at fine V/div
    w(f":TRIG:EDGE:LEV {mid}")
    time.sleep(2.0)
    m2 = meas()
    on = m2["VMAX"] < BAD and m2["VMIN"] < BAD
    inside = on and m2["VMAX"] <= mid + 3.8 * SEQ[i] and m2["VMIN"] >= mid - 3.8 * SEQ[i]
    mid2 = (m2["VMAX"] + m2["VMIN"]) / 2 if on else mid
    span2 = max(m2["VPP"] if on and m2["VPP"] < BAD else 0.0, FLOOR)
    i2 = next((k for k, v in enumerate(SEQ) if v * 8 * 0.6 >= span2), len(SEQ) - 1)
    if inside and i2 == req and abs(mid2 - mid) < 0.5 * SEQ[i]:
        m = m2
        break
    m = m2 if on else m
else:
    raise SystemExit("scope: trace would not fit the screen")

if AVG:
    for c in (f":TRIG:COUP {TC}", ":TRIG:SWE NORM", ":ACQ:TYPE AVER", f":ACQ:AVER {AVG}", ":RUN"):
        w(c)
    time.sleep(max(3.0, AVG * 0.05 + 2.0))
    m = meas()
    print(f"averaged {AVG} captures, trigger {TC} at {mid * 1000:.2f} mV", flush=True)
if SINGLE is not None:
    print(f"CH1 {SEQ[i]} V/div offset {-mid:.3f} V before the step", flush=True)
    LO = None  # report the captured minimum, not the reserved level
    # roll off: from 50 ms/div the scope rolls and a single shot never triggers
    for c in (":TIM:ROLL OFF", ":TRIG:MODE EDGE", f":TRIG:COUP {TC}", ":TRIG:NREJ OFF", ":TRIG:EDGE:SOUR CHAN1",
              f":TRIG:EDGE:SLOP {SLOPE}", f":TRIG:EDGE:LEV {SINGLE}", f":TIM:OFFS {3 * tb}", ":TRIG:SWE SING", ":SING"):
        w(c)
    time.sleep(1.0)
    print("armed", flush=True)
    t0 = time.time()
    while q(":TRIG:STAT?") not in ("STOP", "TD") and time.time() - t0 < WAIT:
        time.sleep(0.1)
    st = q(":TRIG:STAT?")
    time.sleep(0.5)
    m = meas()
    print(f"single {st}", flush=True)
acrms = wave_rms()
print(f"CH1 {SEQ[i]} V/div offset {-mid:.3f} V | VAVG {m['VAVG']:.4f} V  VMAX {m['VMAX']:.4f} V  "
      f"VMIN {m['VMIN']:.4f} V  VPP {m['VPP'] * 1000:.1f} mV  VRMS " + (f"{m['VRMS'] * 1000:.3f} mV" if m["VRMS"] < BAD else "none") + f"  ACRMS {acrms * 1000:.3f} mV  FREQ "
      + (f"{m['FREQ']:.1f} Hz" if m["FREQ"] < BAD else "none"))
shot(out)
if AVG:
    w(":ACQ:TYPE NORM"); w(":TRIG:SWE AUTO")
print("ok", out)
