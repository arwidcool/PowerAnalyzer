from h2 import *
import subprocess,os
ROOT="G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/firmware/main-h417"
def shot(n):
    global p
    import lib
    lib.p.close(); t=time.time()
    r_=subprocess.run([sys.executable,ROOT+'/tools/shot_rx.py','COM17','D:/pa-ui/bench/'+n+'.png'],capture_output=True,text=True,timeout=45,creationflags=0x08000000)
    lib.p.open(); log('shot',n,'%.1f s'%(time.time()-t),r_.stdout.strip()[-160:])
if q('OUTP?')!='0' or not q('SYST:FAUL?').startswith('0'): sys.exit('not safe')
keep=[(c,q(c+'?')) for c in ('VOLT','CURR','VOLT:PROT')]; log('found',keep,'auto',q('SENS:CURR:RANG:AUTO?'),r('panel')[-190:])
try:
    w('VOLT 3.1'); time.sleep(.2); key(4,1); time.sleep(.2); key(5); t=time.time(); time.sleep(1.5)
    log('sweep runs',q('SOUR:SEQ?'),q('VOLT?'),q('MEAS?'))
    if abs(float(q('MEAS:CURR?')))>.005: key(5); sys.exit('load draws current')
    while q('SOUR:SEQ?')[0]!='0' and time.time()-t<30: time.sleep(.3)
    time.sleep(1.5); v=float(q('VOLT?')); log('PASS' if abs(v-3.1)<1e-6 else 'FAIL','set voltage after the sweep, 3.1 before:',v,'OUTP',q('OUTP?'))
    key(5); time.sleep(1.5); key(5); time.sleep(1.5); v=float(q('VOLT?')); log('PASS' if abs(v-3.1)<1e-6 else 'FAIL','after a sweep stopped by the key:',v,'OUTP',q('OUTP?'))
    key(4,3); turn(-6); turn(1); shot('io')
finally:
    out(); [w(c+' '+v) for c,v in keep]; time.sleep(.2); log('back',[q(c+'?') for c,_ in keep])
