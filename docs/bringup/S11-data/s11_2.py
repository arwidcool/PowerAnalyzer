# 11.2/11.3: charge the 1000 uF to 15 V (guard off while charging), output off, scope single on the fall, dis 1
import sys, time, subprocess
exec(open('../F27-data/ramptest.py', encoding='utf-8').read().split('try:')[0])
TAG = sys.argv[1] if len(sys.argv) > 1 else "s11_2"
TB = sys.argv[2] if len(sys.argv) > 2 else '0.02'
cmd('clear', 0.5); cmd('en cos 1', 1.0); cmd('fold 0', 0.5)
cmd('vout 0.300', 0.5); time.sleep(0.5); cmd('k1 1', 0.8); time.sleep(0.5)
cmd('vout 15', 0.5); time.sleep(3); cmd('fold 1', 0.5)
print('keithley charged', lab('get', 'keithley_2000', 'fetch_fresh'), flush=True)
cmd('en cos 0', 0.8); cmd('vout 0', 0.5); cmd('k1', 0.5); cmd('faults', 0.5)
p = subprocess.Popen([sys.executable, '-u', '../../../tools/scope_meas.py', f'{TAG}.png', TB, '15', 'x1',
                      'single=10', 'lo=0', 'wait=20'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                     text=True, encoding='utf-8', creationflags=subprocess.CREATE_NO_WINDOW)
for ln in p.stdout:
    print('scope:', ln.rstrip(), flush=True)
    if ln.startswith('armed'):
        time.sleep(1.0); break
t0 = time.time(); cmd('dis 1', 0.3)
for ln in p.stdout:
    print('scope:', ln.rstrip(), flush=True)
p.wait()
time.sleep(max(0, 1.5 - (time.time() - t0)))
cmd('dis', 0.5); cmd('ads', 1.0)
print('keithley after', lab('get', 'keithley_2000', 'fetch_fresh'), flush=True)
cmd('faults', 0.5)
