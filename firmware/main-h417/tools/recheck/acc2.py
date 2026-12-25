# set voltage against both converters. python -u acc2.py
from cclib import *
w('OUTP ON'); time.sleep(2); bad=[]
try:
    for x in (0.7,2.2,5,7.4,9.9,12.4,13.4,14.1,14.5,15,13.8,9.2,5,3.3):
        w(f'VOLT {x}'); time.sleep(2.6); m=float(q('MEAS:VOLT?')); a=re.search(r'reads ([\d.]+) V.*fast (-?\d+) uV',con('sense',.15)); e=(m-x)*1e3
        if not 0<=e<=.5: bad.append(x)
        print(f'{x} V  MEAS {e:+.3f} mV  slow {(float(a[1])-x)*1e3:+.2f} mV  fast {a[2]} uV' if a else f'{x} {e:+.3f}',flush=True)
finally: w('OUTP OFF'); w('VOLT 5')
print('outside 0 to +0.5 mV:',bad,q('SYST:FAUL?'),q('SYST:STR?'))
