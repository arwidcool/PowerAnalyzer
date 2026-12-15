# 11.5 dis 0 mid-fall + en cos 1 refused; 11.5b auto discharge on en cos 0 and after an OVP trip
import time
exec(open('../F27-data/ramptest.py', encoding='utf-8').read().split('try:')[0])
K = lambda tag: print(tag, 'keithley', lab('get', 'keithley_2000', 'fetch_fresh'), flush=True)
def charge():
    cmd('vout 0', 0.3); cmd('clear', 0.5); cmd('en cos 1', 1.0); cmd('fold 0', 0.5)
    cmd('vout 0.300', 0.5); time.sleep(0.5); cmd('k1 1', 0.8); time.sleep(0.5)
    cmd('vout 15', 0.5); time.sleep(3); cmd('fold 1', 0.5); K('charged')
print('=== 11.5b auto on en cos 0', flush=True)
charge(); cmd('dis auto 1', 0.5); cmd('dis', 0.3); cmd('en cos 0', 0.3)
time.sleep(1.5); cmd('dis', 0.5); cmd('ads', 0.8); K('after auto'); cmd('faults', 0.5)
print('=== 11.5b auto after an OVP trip', flush=True)
charge(); cmd('ovp', 0.3); cmd('ovp 6', 0.5); time.sleep(1.8)
cmd('en', 0.3); cmd('dis', 0.5); cmd('ads', 0.8); K('after trip'); cmd('faults', 0.5)
cmd('ovp 16', 0.5); cmd('ovp', 0.3)
print('=== auto off: en cos 0 leaves it charged', flush=True)
charge(); cmd('dis auto 0', 0.5); cmd('en cos 0', 0.5); cmd('vout 0', 0.3)
time.sleep(1.5); cmd('dis', 0.3); cmd('ads', 0.8); K('auto off')
cmd('dis 1', 0.3); time.sleep(1.5); cmd('dis', 0.5); K('final'); cmd('faults', 0.5)
