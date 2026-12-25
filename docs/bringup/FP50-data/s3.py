# After the restart: read what s2.py left, then put it back.
import re
src=open('s1.py').read(); exec(src[:src.index("if q('OUTP?')")])
if q('OUTP?')!='0' or not q('SYST:FAUL?').startswith('0'): sys.exit('not safe')
def D(): return re.search(r'disp\s+(\d+)',con('set',.35)).group(1)
try:
    d0=D(); chk('average, units, theme (disp)',d0,'50')
    t=r('panel'); log(t[-190:]); chk('fan 60 %','fan 60 %' in t,True); chk('key theme 3','theme 3 ' in t,True)
    key(4,3); shot('after-io'); key(1-1+1); shot('after-sweep')   # trigger rows, sweep: by picture
    if '--back' in sys.argv and d0=='50' and 'fan 60 %' in t and 'theme 3 ' in t:
        opt(3,1,-2); opt(3,2,1); opt(3,3,-4)
        key(4,1); turn(-12); key(12); key(12); typ('3.3'); key(12); typ('2'); key(12)
        opt(4,3,-2); opt(4,6,1); opt(4,7,-1); opt(4,5,-2); opt(4,8,-3); time.sleep(4)
        chk('back: disp',D(),'0'); log(r('panel')[-170:]); key(4,3); shot('back-io'); home()
finally: out()
