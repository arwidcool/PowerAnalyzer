# which voltage moves bring a long hold, and how long after. python -u hold2.py seconds seed [q]
from cclib import *
import random,collections
T=float(sys.argv[1]); random.seed(int(sys.argv[2])); w('VOLT 5'); w('OUTP ON'); time.sleep(1); v=5; C=collections.Counter(); H=[]
t0=time.time(); con('loop',.04)
try:
    while time.time()-t0<T:
        n=random.choice([1,2.5,3.3,5,9,12,14.5]); w(f'VOLT {n}'); t=time.time(); k='up' if n>v else 'down' if n<v else 'same'; C[k]+=1
        while time.time()-t<.45:
            a=time.time(); r=con('loop',.03); m=re.search(r'longest pass (\d+) us, longest task (\S+) (\d+)',r)
            if m and int(m[1])>7000: C[k+' hold']+=1; print(f'{v} to {n}: {1e3*(a-t):.0f} ms after, pass {m[1]} {m[2]}',(re.search(r'interrupts: (.*)',r) or ['',''])[1].strip(),flush=True)
        v=n
finally: w('OUTP OFF'); w('VOLT 5'); print(dict(C),q('SYST:FAUL?'))
