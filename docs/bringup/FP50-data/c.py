from h2 import *
log('before',q('OUTP?')); log('OUTPUT key off: OUTP',on(False)); time.sleep(.5); log(q('MEAS?'),u())
try:
    home(); key(5); typ('5'); key(12); time.sleep(.2); log('on',on(True)); time.sleep(1.5)
    for n in ('LOW','MID','HIGH','Auto'):
        opt(0,3,1); time.sleep(1); log('output on, range',n,'> RANG',q('SENS:CURR:RANG?'),'auto',q('SENS:CURR:RANG:AUTO?'),'MEAS',q('MEAS?'),'OUTP',q('OUTP?'),u())
    home(); key(5); turn(-2); key(12); time.sleep(1.5); log('knob -0.2 V, output on: VOLT',q('VOLT?'),'MEAS',q('MEAS?'))
    home(); log('key off',on(False)); time.sleep(.5); log(q('MEAS?'),u())
finally: out()
