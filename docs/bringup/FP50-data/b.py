from h import *
import re
def ui():
    t=con('ui',.3); m=re.search(r'flags ([0-9a-f]{4}), mode (\d), range (\d), trip (\d+)',t); return (int(m[1],16),int(m[2]),int(m[3]),int(m[4])) if m else (0,9,9,9)
if q('OUTP?')=='1' or not q('SYST:FAUL?').startswith('0'): sys.exit('not safe')
home(); log('set',q('VOLT?'),q('CURR?'),q('VOLT:PROT?'))
key(9); t=time.time()
while q('OUTP?')!='1' and time.time()-t<5: time.sleep(.05)
log('OUTPUT key on: OUTP',q('OUTP?'),'after %.2f s'%(time.time()-t)); time.sleep(1.5); log('MEAS',q('MEAS?'),'ui flags %04x mode %d range %d trip %d'%ui())
i=abs(float(q('MEAS:CURR?'))); 
if i>.005: key(9); sys.exit('load is drawing %g A, stopped'%i)
for v in ('5','12','1.8'):
    key(5); typ(v); key(12); 
    if v=='12': log('12 V over the 9 V limit:')
    time.sleep(1.5); log('typed',v,'VOLT',q('VOLT?'),'MEAS',q('MEAS?'),'OUTP',q('OUTP?'),'ui %04x mode %d range %d trip %d'%ui(),q('SYST:FAUL?'))
    if ui()[3]:
        key(12); time.sleep(.5); log('ENTER clears the trip: ui %04x mode %d range %d trip %d'%ui(),q('SYST:FAUL?'),'OUTP',q('OUTP?'))
        key(5); typ('5'); key(12); time.sleep(.2); key(9); time.sleep(2); log('on again after the trip: OUTP',q('OUTP?'),q('MEAS?'))
for n in ('LOW','MID','HIGH','Auto'):
    opt(0,3,1); time.sleep(1); log('output on, range',n,'>',q('SENS:CURR:RANG?'),'auto',q('SENS:CURR:RANG:AUTO?'),'MEAS',q('MEAS?'),'OUTP',q('OUTP?'))
home(); key(9); time.sleep(.5); log('OUTPUT key off: OUTP',q('OUTP?'),'MEAS',q('MEAS?'),q('SYST:FAUL?'))
