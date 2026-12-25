from h2 import *
def az(): return re.search(r'auto-zero:[^\r\n]*',con('cal show',.8)).group(0)
if not q('SYST:FAUL?').startswith('0') or q('OUTP?')!='0': sys.exit('not safe')
try:
    log(az()); con('cal uz -8470',.4); log(az())
    log('on',on(True)); time.sleep(3); log('MEAS at 5 V, was 8.459 uA before the zero key:',q('MEAS?')); time.sleep(1); log(q('MEAS?'))
finally:
    out(); log(q('VOLT?'),q('CURR?'),q('VOLT:PROT?'),az())
