# zrestart.py OUT X S [soak_up soak_down]: 11.4 V 10 s, off N s, on at 5 V 16 s; page reading by time after switch-on.
# Band off unless given. 'cal empty X S' for the run. N = 2, 2, 20 s. Relay closed, nothing on the posts.
import socket, sys, time
sys.argv_keep = sys.argv[:]
out, X, S = sys.argv[1], sys.argv[2], sys.argv[3]
band = sys.argv[4:6] if len(sys.argv) > 5 else ["0", "0"]
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
SP = "D:/pio-build/tmp/spool/readings.log"
def scpi(*cmds):
    s = socket.create_connection((__import__('os').environ.get('PA_IP','192.168.0.104'), 5025), 3); s.settimeout(4); f = s.makefile("rb"); r = None
    for c in cmds:
        s.sendall((c + "\n").encode())
        if "?" in c: r = f.readline().decode().strip()
        else: time.sleep(0.15)
    s.close(); return r
def say(t):
    print(t, flush=True); open(out, "a", encoding="utf-8").write(t + "\n")
def rows(t0):
    r = []
    for l in open(SP):
        p = l.split()
        if len(p) == 3 and p[1] != "E" and float(p[0]) >= t0: r.append((float(p[0]), float(p[1]), float(p[2])))
    return r
B = [(1, 2), (2, 4), (4, 6), (6, 10), (10, 15)]
f = scpi("SYST:FAUL?")
say(f"11.4 V 10 s, off N s, on at 5 V: reading by time after switch-on, cal empty {X} {S}, cal soak {band[0]} {band[1]}, relay closed; {time.strftime('%H:%M:%S')}; fault before: {f}")
if not f.startswith("0"): sys.exit(1)
zcatch.cout(f"cal soak {band[0]} {band[1]}", 0.4); zcatch.cout("cal learn 0", 0.4); zcatch.cout(f"cal empty {X} {S}", 0.4)
scpi("CURR 0.1", "VOLT 11.4", "OUTP ON")
try:
    for n in (2, 2, 20):
        time.sleep(10); scpi("OUTP OFF", "VOLT 5"); t = time.time(); time.sleep(n); scpi("OUTP ON"); time.sleep(16.5)
        r = [x for x in rows(t) if x[1] > 0.3]
        t0 = r[0][0]; s = f"off {n:2d} s:"
        for a, b in B:
            v = [x[2] for x in r if a <= x[0] - t0 < b]
            s += f" {a}-{b} s {sum(v)/len(v):+6.0f}," if v else ""
        say(s.rstrip(",") + " nA")
        scpi("OUTP OFF", "VOLT 11.4"); time.sleep(3.3); scpi("OUTP ON")
finally:
    scpi("OUTP OFF", "VOLT 0")
    zcatch.cout("cal soak 350 900", 0.4); zcatch.cout("cal learn 1", 0.4); zcatch.cout("cal empty 3 0", 0.4)
    say("fault after: " + str(scpi("SYST:FAUL?")))
