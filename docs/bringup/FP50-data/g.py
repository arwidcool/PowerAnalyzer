from h2 import *
try:
    home(); key(5); typ('5'); key(12); time.sleep(.2); log('on',on(True)); time.sleep(2)
    log('before zero, output on, MEAS',q('MEAS?')); key(7); time.sleep(1); log('ZERO key, output on: MEAS',q('MEAS?'),q('SYST:ERR?'))
    log('off',on(False)); time.sleep(1.5)
    t=time.time(); key(7); time.sleep(.3); z=q('SENS:CURR:ZERO?'); log('ZERO key, output off: ZERO?',z)
    while time.time()-t<75:
        z=q('SENS:CURR:ZERO?')
        if z.startswith('0'): break
        time.sleep(1)
    log('zero finished after %.0f s:'%(time.time()-t),z,q('SYST:FAUL?'))
    time.sleep(.5); log('on',on(True)); time.sleep(2); log('after the full zero, output on, 5 V: MEAS',q('MEAS?')); log('off',on(False))
finally:
    w('OUTP 0'); time.sleep(.3); w('VOLT 5'); w('CURR 0.1'); w('VOLT:PROT 16'); con('panel vol 100'); time.sleep(3)
    log('left:',q('OUTP?'),q('VOLT?'),q('CURR?'),q('VOLT:PROT?'),q('SENS:CURR:RANG:AUTO?'),q('SYST:RSEN?'),q('SYST:FAUL?'),q('SYST:ERR?'),r('panel')[90:200],r('fold')[:20],r('power')[:60],r('dis')[:40])
