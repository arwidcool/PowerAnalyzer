# F28 wiring check: Keithley DCI in series OUT+ -> AMPS, LO -> KP184 +, KP - -> OUT-. 1 V, 100 mA limit.
import time
exec(open(__file__.replace("F28-data\\wirecheck.py", "F27-data\\ramptest.py").replace("F28-data/wirecheck.py", "F27-data/ramptest.py"),
          encoding="utf-8").read().split("try:")[0])
def rd(label):
    time.sleep(1.0)
    o = cmd("ads", 0.6)
    outp = [p for p in o.split("|") if "OUT+" in p]
    print(f"{label}: keithley {lab('get','keithley_2000','fetch')} A  KP I {lab('get','kunkin_kp184','i_meas')}  board {outp[:1]}", flush=True)
try:
    lab("set", "kunkin_kp184", "load_on", "false")
    print("dci:", lab("set", "keithley_2000", "function", "CURR:DC", "--confirmed"), flush=True)
    lab("set", "keithley_2000", "autorange_dci", "false", "--confirmed"); lab("set", "keithley_2000", "range_dci", "3", "--confirmed")
    print("keithley func", lab("get", "keithley_2000", "function"), "range", lab("get", "keithley_2000", "range_dci"), flush=True)
    rd("output off")
    cmd("clear", 0.3); cmd("en lmr 1", 0.8); cmd("iset ma 100"); cmd("range auto"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("vout 1", 0.8)
    rd("1 V, KP off")
    lab("set", "kunkin_kp184", "mode", "CC"); lab("set", "kunkin_kp184", "cc_set", "0.050"); lab("set", "kunkin_kp184", "load_on", "true")
    rd("1 V, KP CC 50 mA")
    cmd("faults", 0.5)
finally:
    lab("set", "kunkin_kp184", "load_on", "false")
    off(); time.sleep(0.5); print("after off: keithley", lab("get", "keithley_2000", "fetch"), flush=True)
