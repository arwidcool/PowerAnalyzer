# S10.1: trigger 15 mV under the scope's own no-load reading (Keithley shows a 30 mV drop). Scope scale untouched.
import time, socket
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
sc = socket.create_connection(("192.168.0.130", 5555), timeout=5)
def sw(c): sc.sendall((c + "\n").encode())
def sq(c):
    sw(c); d = b""
    while not d.endswith(b"\n"): d += sc.recv(4096)
    return d.decode().strip()
def kf():
    try: return float(lab("get", "keithley_2000", "fetch_fresh").strip('"'))
    except ValueError: return float("nan")
try:
    print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 3000"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("range high", 0.5); cmd("vout 15", 1.2); time.sleep(1.0)
    sw(":TRIG:SWE AUTO"); sw(":RUN"); time.sleep(1.5)
    avg = float(sq(":MEAS:ITEM? VAVG,CHAN1"))
    lev = round(avg - 0.015, 4)
    print(f"no load: keithley {kf():.4f} V, scope {avg:.4f} V -> trigger {lev:.4f} V", flush=True)
    for c in (":TRIG:MODE EDGE", ":TRIG:COUP DC", ":TRIG:EDGE:SOUR CHAN1", ":TRIG:EDGE:SLOP NEG", f":TRIG:EDGE:LEV {lev}",
              ":TRIG:SWE SING", ":SING"):
        sw(c)
    time.sleep(1.0)
    print("scope", sq(":TRIG:STAT?"), "level", sq(":TRIG:EDGE:LEV?"), flush=True)
    print("KP on:", lab("set", "kunkin_kp184", "load_on", "true"), flush=True)
    time.sleep(0.8)
    print(f"loaded: keithley {kf():.4f} V  KP {lab('get','kunkin_kp184','i_meas')} A | scope {sq(':TRIG:STAT?')}", flush=True)
    print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
    time.sleep(0.5)
    print(f"after: keithley {kf():.4f} V", flush=True)
    cmd("faults", 0.5)
finally:
    off()
