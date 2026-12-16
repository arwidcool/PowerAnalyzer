# Is the range bouncing with the KP184 at 20 to 50 mA the load or the firmware? Raw samples, range auto and fixed. 12-16
import re, sys, time
src = open(__file__.replace("kpwave", "rangeload"), encoding="utf-8").read().split("\ntry:")[0].replace("rangeload", "kpwave"); exec(src)
SC = {0: 1 / 4.0, 1: 25.0, 2: 2500.0}   # uA per uV * 1: LOW 4 uV/nA, MID 25 nA/uV, HIGH 2.5 uA/uV (nA per uV below)
def wave(n=2000):
    s.reset_input_buffer(); s.write(f"log {n}\r".encode()); t = time.perf_counter(); b = b""
    while time.perf_counter() - t < 3:
        b += s.read(65536)
        if b.count(b"\n") > 20 and s.in_waiting == 0 and time.perf_counter() - t > 1.2: break
    return b.decode("utf-8", "replace")
try:
    kp("load_on", "false"); kp("mode", "CC")
    for c in ("clear", "vout 0", "range auto", "iset ma 1000"): cmd(c)
    cmd("range extend 1", .5, None); cmd("en lmr 1", .6, None); cmd("en cos 1", .9, None); cmd("acq start", .5, None); cmd("k1 1", .6, None); cmd("vout 5", .8, None)
    for ma in (20, 35, 45, 60):
        kp("cc_set", str(ma / 1000)); kp("load_on", "true"); time.sleep(.8)
        for r in ("mid", "high", "auto"):
            cmd("range " + r, .5, None); cmd("acq stats", .6, None); a = moves(); time.sleep(1)
            q = " ".join(cmd("acq stats", .6, None).split()); b = moves()
            m = re.findall(r"(IN[012]) .*?I mean (\S+) (\S+) min (\S+) (\S+) max (\S+) (\S+) rms (\S+) (\S+)", q)
            print(f"KP {ma} mA, range {r:4}: changes {a} -> {b} |", "; ".join(f"{x[0]} mean {x[1]} {x[2]} min {x[3]} {x[4]} max {x[5]} {x[6]} rms {x[7]} {x[8]}" for x in m), flush=True)
finally:
    print("load off:", kp("load_on", "false"), flush=True)
    for c, w in (("range auto", .3), ("range extend", .3), ("vout 0", .6), ("k1 0", .3), ("acq stop", .3), ("en cos 0", .2), ("en lmr 0", .2), ("faults", .3)): print(f"[{c}]", " ".join(cmd(c, w, None).split())[:200], flush=True)
