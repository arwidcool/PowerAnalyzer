from h2 import *
try:
    key(4,1); time.sleep(.2); log('sweep page; idle',q('SOUR:SEQ?')); 
    t0=time.time(); key(5); seen=0; refused=0
    while time.time()-t0<22:
        a=q('SOUR:SEQ?'); log('%.1f s'%(time.time()-t0),'SEQ',a,'VOLT',q('VOLT?'),'MEAS',q('MEAS?').split(',')[0],'OUTP',q('OUTP?'))
        if a[0]=='1': seen=1
        if seen and not refused and time.time()-t0>3: w('VOLT 1'); refused=1; log('VOLT 1 during the sweep:',q('SYST:ERR?'))
        if seen and a[0]=='0': break
        time.sleep(1)
    log('sweep ended',u(),q('SYST:FAUL?'))
    turn(-12); key(12); turn(0); key(12); typ('2.5'); key(12); typ('1.5'); key(12); time.sleep(.3)   # step 1: hold, 2.5 V, 1.5 s
    key(5); time.sleep(1); log('step 1 edited to 2.5 V 1.5 s: SEQ',q('SOUR:SEQ?'),'VOLT',q('VOLT?'),'MEAS',q('MEAS?').split(',')[0]); time.sleep(1.2); log('SEQ',q('SOUR:SEQ?'))
    key(5); time.sleep(.5); log('sweep key stops it: SEQ',q('SOUR:SEQ?'),'OUTP',q('OUTP?'))
    turn(-12); key(12); key(12); typ('3.3'); key(12); typ('2'); key(12); time.sleep(.3); log('step 1 back to 3.3 V 2 s')
finally: out()
