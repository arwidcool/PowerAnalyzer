"""creepab.py TEST RUN [first]: one step test with the capacitor model as before (cal creep 0) and with the creep model
(cal creep 1), back to back, same start: output off 60 s before each. first = 0 or 1, which goes first (swap it between runs).
TEST: spike, zero-visit, big, sweep (60 s), settle (20 s dwells, zsoak2.py), restart (zrestart.py).
Relay closed, nothing on the posts. Needs pa_monitor.py --spool on the board. Raw reading only: soak band off.
Files zcr<creep>-TEST-RUN.txt. Leaves the output off and cal creep 0. PA_IP = board address."""
import os, socket, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); os.chdir(HERE)
IP = os.environ.setdefault('PA_IP', '192.168.0.104')
TEST, RUN = sys.argv[1], sys.argv[2]; first = int(sys.argv[3]) if len(sys.argv) > 3 else 0
CMD = {'spike': ['zreplay.py', 'zreplay-spike.txt', '@'], 'zero-visit': ['zreplay.py', 'zreplay-zero-visit.txt', '@'],
       'big': ['zreplay.py', 'zreplay-big.txt', '@'], 'sweep': ['zsweep.py', '@', '60'],
       'settle': ['zsoak2.py', '@', '5:20,12:20,3.3:20,15:20,5:20,1:15'], 'restart': ['zrestart.py', '@', '3', '0']}[TEST]
def ask(c):
    s = socket.create_connection((IP, 5025), 3); s.settimeout(4); s.sendall((c + '\n').encode())
    r = s.recv(200).decode().strip() if '?' in c else ''; s.close(); return r
def knob(*c):
    r = subprocess.run([sys.executable, 'zknob.py', *c], capture_output=True, text=True, timeout=30, creationflags=0x08000000).stdout.strip()
    print('  ', c, '->', r.replace('\n', ' | ')[:160], flush=True); return r
def fault():
    f = ask('SYST:FAUL?')
    if not f.startswith('0'): print('FAULT, stopped:', f, flush=True); sys.exit(1)
try:
    for m in (first, 1 - first):
        fault(); ask('OUTP OFF'); ask('VOLT 0'); knob('cal soak 0 0', 'cal creep %d' % m)
        print('--- %s run %s, creep %d, rest 60 s, %s' % (TEST, RUN, m, time.strftime('%H:%M:%S')), flush=True); time.sleep(60)
        out = 'zcr%d-%s-%s.txt' % (m, TEST, RUN)
        if subprocess.run([sys.executable, '-u', CMD[0]] + [out if a == '@' else a for a in CMD[1:]], creationflags=0x08000000).returncode: sys.exit(1)
finally:
    ask('OUTP OFF'); ask('VOLT 0'); knob('cal creep 0'); fault()
