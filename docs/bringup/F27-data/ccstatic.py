# F27: does CC clamp at all? Guard off (fold 0) for this check only, limit 20 mA, load CR 1000 R then 250 R.
import time
exec(open(__file__.replace("ccstatic.py", "ramptest.py"), encoding="utf-8").read().split("try:")[0])
def rd(label):
    for i in range(3):
        time.sleep(0.7)
        print(f"{label} #{i}: keithley {kth()}  load V {lab('get','kunkin_kp184','v_meas')}  load I {lab('get','kunkin_kp184','i_meas')}", flush=True)
    cmd("ads", 0.8)
try:
    lab("set", "kunkin_kp184", "load_on", "false"); lab("set", "kunkin_kp184", "mode", "CR")
    cmd("clear", 0.3); cmd("fold 0", 0.3)
    cmd("en lmr 1", 0.8); cmd("iset ma 20"); cmd("range high"); cmd("en cos 1", 1.5); cmd("k1 1", 0.8)
    cmd("vout 10", 0.8); time.sleep(0.3)
    lab("set", "kunkin_kp184", "cr_set", "1000"); lab("set", "kunkin_kp184", "load_on", "true"); rd("1000 R")
    lab("set", "kunkin_kp184", "cr_set", "250"); rd("250 R (2x the limit)")
    lab("set", "kunkin_kp184", "cr_set", "500"); rd("500 R (at the limit)")
    cmd("range", 0.5); cmd("faults", 0.5)
finally:
    off(); cmd("fold 1", 0.3); time.sleep(0.5); print("after off: keithley", kth(), flush=True); cmd("fold", 0.5)
