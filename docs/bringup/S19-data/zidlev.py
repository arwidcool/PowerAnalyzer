# zidlev.py out.txt V,V,..: output OFF the whole time. Sets the setpoint only (vout V), waits 9 s, then 4 readings 1 s apart
# of the idle OUT+ (cal terms) and the followed auto-zero (cal show): how the idle zero moves with the idle voltage.
import sys, time, re, statistics as S
sys.path.insert(0, "D:/pio-build/tmp/z"); from nlib import Con
c = Con(); o = open(sys.argv[1], "w")
def P(s): print(s, flush=True); o.write(s + "\n"); o.flush()
P("setpoint_V out_uV az_low_nA na_nA")
try:
    for v in sys.argv[2].split(","):
        c(f"vout {v}", .4); time.sleep(9)
        ou = []; az = []; na = []
        for i in range(4):
            a = c("cal terms", .35); b = c("cal show", .6)
            m = re.search(r"na (-?\d+).*?out (-?\d+) uV", a); z = re.search(r"auto-zero: low (-?\d+) nA", b)
            if m and z: na.append(int(m.group(1))); ou.append(int(m.group(2))); az.append(int(z.group(1)))
            time.sleep(.6)
        P(f"{v:>5} {S.mean(ou):9.0f} {S.mean(az):7.1f} {S.mean(na):6.1f}   {az}")
finally:
    c("vout 0", .4)
