import re
src=open('s1.py').read(); exec(src[:src.index("if q('OUTP?')")])
if q('OUTP?')!='0' or not q('SYST:FAUL?').startswith('0'): sys.exit('not safe')
w0=re.search(r'disp\s+(\d+)',con('set',.35)); log('disp',w0 and w0.group(1),r('panel')[-190:])
key(4,3); shot('fin-io'); key(4,1); shot('fin-sweep'); home(); log(q('OUTP?'),q('SYST:FAUL?'))
