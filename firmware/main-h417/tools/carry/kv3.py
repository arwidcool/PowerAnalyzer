# carry-over into the voltage reading by voltage, three currents. python -u kv2.py out.csv V...
import atexit
exec(open('kv.py').read().split("w('OUTP ON')")[0])
def slowat(x):
    for _ in range(8):
        s=slow()
        if abs(s-x)<.008: return s
        time.sleep(.4)
    return float('nan')
f=open(sys.argv[1],'x'); LL=[float(a) for a in sys.argv[2].split(',')]; X=[float(a) for a in sys.argv[3:]]
_kp=kp
def kp(i,v):
    for n in range(3):
        try: return _kp(i,v)
        except subprocess.TimeoutExpired: print('load slow to answer',flush=True)
    raise SystemExit('load does not answer')
w('OUTP ON'); con('range mid',.2); kp('mode','CC'); on=False
try:
    for j,x in enumerate(X):
        w(f'VOLT {x}'); L=LL[::(1 if j%2==0 else -1)]
        for I in L:
            if I and not on: kp('cc_set',I); kp('load_on','true'); on=True
            elif I: kp('cc_set',I)
            elif on: kp('load_on','false'); on=False
            if I==0: con('range mid',.05)
            time.sleep(1.2); s=slowat(x); v,i,n=meas(f'{x}-{int(I*1e3)}'); s2=slowat(x)
            print(x,I,round(i,1),round(v,3),s,s2,sep=',',file=f,flush=True)
            print(f'{x} V {I*1e3:.0f} mA  I code {i:.0f}  slow {s:.4f} {s2:.4f}  fast-slow {(v*2.5/65536/.153976-s2)*1e3:+.2f} mV',flush=True)
finally:
    w('OUTP OFF'); w('VOLT 5'); con('range auto',.2); kp('load_on','false'); print(q('SYST:FAUL?'),q('SYST:STR?'))
