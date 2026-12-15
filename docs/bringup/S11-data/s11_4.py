# 11.4 guard time-out: Riden holds the posts at 5 V (100 mA limit), dis 1 must stop at 10 s with fault 40
import time
exec(open('../F27-data/ramptest.py', encoding='utf-8').read().split('try:')[0])
R = 'riden_rd6030'
def rid(tag):
    print(tag, 'riden', lab('get', R, 'output'), lab('get', R, 'vout'), 'V', lab('get', R, 'iout'), 'A', flush=True)
try:
    cmd('vout 0', 0.3); cmd('en cos 0', 0.5); cmd('k1', 0.3); cmd('dis', 0.3); cmd('clear', 0.3)
    rid('before')
    for k, v in (('output', 'false'), ('vset', '5'), ('iset', '0.1'), ('ovp_level', '6'), ('ocp_level', '0.2')):
        print('set', k, v, lab('set', R, k, v), flush=True)
    for k in ('vset', 'iset', 'ovp_level', 'ocp_level'): print('read', k, lab('get', R, k), flush=True)
    print('set output true', lab('set', R, 'output', 'true'), flush=True)
    time.sleep(1.5); rid('on'); cmd('ads', 0.8)
    kv = lab('get', 'keithley_2000', 'fetch_fresh'); print('keithley', kv, flush=True)
    if not (4.8 < float(kv) < 5.2):
        print('ABORT: posts not at 5 V, check the Riden wiring', flush=True); raise SystemExit
    t0 = time.time(); cmd('dis 1', 0.3)
    while time.time() - t0 < 12.5:
        time.sleep(1.0)
        print(f't {time.time() - t0:5.1f} s', flush=True); rid('  '); cmd('dis', 0.3)
    cmd('faults', 0.5)
finally:
    print('set output false', lab('set', R, 'output', 'false'), flush=True)
    time.sleep(0.5); rid('end'); cmd('dis', 0.3)
