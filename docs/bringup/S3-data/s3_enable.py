import socket, serial, time
sc = socket.create_connection(("192.168.0.130", 5555), timeout=5)
def w(c): sc.sendall((c + "\n").encode()); time.sleep(0.05)
def q(c):
    sc.sendall((c + "\n").encode()); b = b""
    while not b.endswith(b"\n"): b += sc.recv(256)
    return b.decode().strip()
ser = serial.Serial("COM17", 115200, timeout=0.05)
def cmd(c, hold=0.4):
    ser.write((c + "\r").encode()); t0 = time.time(); b = b""
    while time.time() - t0 < hold: b += ser.read(256)
    out = b.decode(errors="replace")
    for l in out.splitlines():
        if any(k in l for k in ("EN_", "refused", "ISET", "VSET", "PG_LMR")): print("   board:", l.strip(), flush=True)
    return out
def off(why):
    cmd("en cos 0"); print("EN_COS OFF:", why, flush=True); raise SystemExit(1)

cmd("en cos 0", 0.6)
# scope: CH1 10x DC, 200 mV/div, zero 2 div up from the bottom; 2 ms/div; single trigger at 60 mV rising
for c in (":CHAN1:DISP 1", ":CHAN1:PROB 10", ":CHAN1:COUP DC", ":CHAN1:BWL 20M", ":CHAN1:SCAL 0.05", ":CHAN1:OFFS -0.15",
          ":TIM:SCAL 0.002", ":TIM:OFFS 0.008", ":ACQ:TYPE NORM", ":TRIG:MODE EDGE", ":TRIG:EDGE:SOUR CHAN1",
          ":TRIG:EDGE:SLOP POS", ":TRIG:EDGE:LEV 0.15", ":TRIG:SWE SING"):
    w(c)
w(":TRIG:SWE AUTO"); w(":RUN"); time.sleep(0.6)
print("probe", q(":CHAN1:PROB?"), f" LDO off: VLDO avg {float(q(':MEAS:ITEM? VAVG,CHAN1'))*1000:.1f} mV, max {float(q(':MEAS:ITEM? VMAX,CHAN1'))*1000:.1f} mV", flush=True)
w(":TRIG:SWE SING"); w(":SING")
t0 = time.time()
while q(":TRIG:STAT?") != "WAIT":
    if time.time() - t0 > 3: raise SystemExit("scope did not arm: not enabling")
    time.sleep(0.1)
print("armed: WAIT", flush=True)
cmd("en cos 1", 0.5)
time.sleep(0.3)
st = q(":TRIG:STAT?")
print("after enable, trigger:", st, "(STOP/TD = VLDO went past 150 mV, WAIT = no spike)", flush=True)
if st in ("STOP", "TD"):
    vmax = float(q(":MEAS:ITEM? VMAX,CHAN1"))
    if vmax > 1e30: off("captured but no valid VMAX")
    print(f"captured VMAX {vmax*1000:.1f} mV", flush=True)
    if vmax > 1.0: off(f"spike {vmax:.2f} V > 1 V")
w(":TRIG:SWE AUTO"); w(":RUN"); time.sleep(0.6)
va, vm = float(q(":MEAS:ITEM? VAVG,CHAN1")), float(q(":MEAS:ITEM? VMAX,CHAN1"))
if va > 1e30 or vm > 1e30: off("no valid steady reading")
print(f"steady VLDO: avg {va*1000:.1f} mV, max {vm*1000:.1f} mV", flush=True)
if va > 1.0 or vm > 1.0: off("VLDO over 1 V")
cmd("en lmr", 0.3)
print("LDO ON, holding. Probe now.", flush=True)
