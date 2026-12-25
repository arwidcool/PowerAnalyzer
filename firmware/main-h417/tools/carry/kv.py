# how much of the current reading before it is left in the voltage reading, by voltage. python -u kv.py
from cclib import *
import numpy as np
def slow():
    a=re.search(r'reads ([\d.]+) V',con('sense',.12)); return float(a[1]) if a else float('nan')
def meas(tag):
    c,k,v=raw(.3,f'D:/pio-build/raw/kv-{time.strftime("%m%d-%H%M%S")}-{tag}.bin'); ok=v==0
    return float(c[ok&(k==3)].mean()), float(c[ok&(k<3)].mean()), int((ok&(k<3)).sum())
w('OUTP ON'); con('range mid',.2); print(kp('mode','CC'),kp('cc_set',.045))
try:
    for x in (5,11,12.6,13.2,13.6,14,14.5,15):
        r=[]
        for on in (0,1):
            if on: kp('load_on','true')
            else: w(f'VOLT {x}')
            time.sleep(2.2); v,i,n=meas(f'{x}-{on}'); s=slow(); r.append((v,i,s))
        kp('load_on','false'); con('range mid',.05)
        e=[(a[0]*2.5/65536/.153976-a[2])*1e3 for a in r]; di=r[1][1]-r[0][1]
        print(f'{x} V  I codes {r[0][1]:.0f} {r[1][1]:.0f}  slow {r[0][2]:.4f} {r[1][2]:.4f}  fast-slow {e[0]:+.2f} {e[1]:+.2f} mV  left {(e[1]-e[0])/1e3*.153976/2.5*65536/di*65536:+.1f} /65536',flush=True)
finally:
    kp('load_on','false'); con('range auto',.2); w('OUTP OFF'); w('VOLT 5'); print(q('SYST:FAUL?'),q('SYST:STR?'))
