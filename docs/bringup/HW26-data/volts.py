# HW-26 26.1: first output on the changed board, 1-15 V, no load, limit 100 mA. Keithley DCV alone on the posts. Stops on the first bad point.
import time
exec(open(__file__.replace("\\","/").replace("HW26-data/volts.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def off():   # KP184 is not connected: never touch it
    cmd("vout 0", 0.8); cmd("k1 0", 0.3); cmd("en cos 0", 0.3); cmd("en lmr 0", 0.3)
def kf():
    try: return float(lab("get","keithley_2000","fetch_fresh").strip('"'))
    except ValueError: return float("nan")
def point(v,tag=""):
    out=cmd(f"vout {v}",0.6); time.sleep(1.2); k=[kf() for _ in range(3)]; m=sum(k)/3; ok=abs(m-v)<=0.03+0.004*v and max(k)-min(k)<0.01
    print(f"{tag}{v} V: keithley {m:.4f} V, spread {(max(k)-min(k))*1e3:.2f} mV  {'ok' if ok else 'BAD'}",flush=True)
    f=cmd("faults",0.4)
    if not ok or "TRIP" in out: raise SystemExit("stopped at %g V"%v)
try:
    print("keithley before:",kf(),"filter",lab("get","keithley_2000","filter_dcv"),flush=True)
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); cmd("range auto"); cmd("en cos 1",1.5); cmd("k1 1",0.8)
    print("at 0 V:",kf(),flush=True)
    for v in (1,2,3.3,5,8,10,12,15): point(v)
    cmd("range",0.4); cmd("supply",0.5)
    for v in (10,5,1): point(v,"down ")
finally:
    off(); time.sleep(0.5); print("after off: keithley",kf(),flush=True); cmd("faults",0.5)
