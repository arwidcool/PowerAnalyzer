# the worst points of vcal3-2 again, each followed for about 14 s: output and fast reading against the Keithley
import re,sys,time; sys.argv=["x"]
src=open(__file__.replace("vsettle","vcal3"),encoding="utf-8").read().split("V=[float")[0]; exec(src)
try:
    s.sendall(b"CURR 0.1;:SENS:APER 0.1;VOLT 9.5;OUTP ON\n"); q("OUTP?")
    for v in (9.5,11.5,13.2,15,12):
        note(f"{v} V, settling against the Keithley"); s.sendall(f"VOLT {v}\n".encode()); t=time.time(); o=[]
        for d in (3,5,7,9,11,13):
            time.sleep(max(0,t+d-time.time())); a=[float(q("MEAS:VOLT?"))]; k=float(lab("get","keithley_2000","fetch")); a.append(float(q("MEAS:VOLT?"))); k=(k+float(lab("get","keithley_2000","fetch")))/2; a.append(float(q("MEAS:VOLT?")))
            m=re.search(r"reads (-?[\d.]+) V.*?trim (-?[\d.]+)",con("sense")); fa=sum(a)/3
            o.append(f"{d:2}s out {(k-v)*1e3:+.2f} slow-K {(float(m[1])-k)*1e3:+.2f} fast-K {(fa-k)*1e3:+.2f}")
        print(f"{v:5} V, Keithley {k:.5f}\n   "+"\n   ".join(o),flush=True)
finally:
    s.sendall(b"OUTP OFF;VOLT 0;:SENS:APER 0.01\n"); time.sleep(2); print("OUTP",q("OUTP?"),q("SYST:FAUL?")); note("Done, output off")
