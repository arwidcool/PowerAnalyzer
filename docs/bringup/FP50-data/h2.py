from h import *
import re
def ui():
    for _ in range(6):
        m=re.search(r'flags ([0-9a-f]{4}), mode (\d), range (\d), trip (\d+),',con('ui',.3))
        if m: return (int(m[1],16),int(m[2]),int(m[3]),int(m[4]))
    raise SystemExit('ui: no answer')
def u(): return 'ui %04x mode %d range %d trip %d'%ui()
def on(want):
    if (q('OUTP?')=='1')!=want:
        key(9); t=time.time()
        while (q('OUTP?')=='1')!=want and time.time()-t<5: time.sleep(.05)
    return q('OUTP?')
def out():
    w('OUTP 0'); time.sleep(.3); log('end OUTP',q('OUTP?'),q('SYST:FAUL?'))
