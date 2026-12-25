import re
src=open('s1.py').read(); exec(src[:src.index("if q('OUTP?')")])
if q('OUTP?')!='0' or not q('SYST:FAUL?').startswith('0'): sys.exit('not safe')
def D(): return re.search(r'disp\s+(\d+)',con('set',.35)).group(1)
try:
    home(); key(1); key(5); key(6); key(7); turn(10); key(8); turn(-5); shot('graph')
    key(2); key(5); key(6); turn(1); shot('stats')
    key(3); key(5); turn(3); turn(-3); key(5); log('log keys sent',u(),q('SYST:FAUL?'))
    log('before: disp',D(),r('panel')[-170:])
    opt(3,1,2); opt(3,2,1); opt(3,3,4)                      # D5, Fall, 40 %
    key(4,1); turn(-12); key(12); key(12); typ('2.6'); key(12); typ('1.5'); key(12)   # sweep step 1
    opt(4,3,2); opt(4,6,1); opt(4,7,1); opt(4,5,2); opt(4,8,3); time.sleep(4)
    log('left: disp',D(),'(0.5 s, mAh, Focused = 50)',r('panel')[-170:])
    key(4,3); shot('left')
    home()
finally: out(); log([q(c+'?') for c in ('VOLT','CURR','VOLT:PROT')])
