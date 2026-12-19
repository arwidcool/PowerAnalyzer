# zdist.py OUT.txt : is the board in the disturbed state? 3.0 V after a rise and after a fall, relay closed, nothing on
# the posts, before and after a KORAD power cycle. Readings come from the live page's spool.
import os, socket, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pspool
OUT = open(sys.argv[1], "a", encoding="utf-8")
RD = "D:/pio-build/tmp/spool/readings.log"
LAB = r"C:\Users\CIA\Documents\Lab Interface"
def say(*a):
    s = time.strftime("%H:%M:%S ") + " ".join(str(x) for x in a)
    print(s, flush=True); OUT.write(s + "\n"); OUT.flush()
def scpi(*cmds):
    out = []
    s = socket.create_connection(("192.168.0.104", 5025), timeout=5)
    for c in cmds:
        s.sendall((c + "\n").encode())
        if "?" in c:
            s.settimeout(3); buf = b""
            try:
                while not buf.endswith(b"\n"):
                    d = s.recv(4096)
                    if not d: break
                    buf += d
            except socket.timeout: pass
            out.append(buf.decode(errors="replace").strip())
        else: time.sleep(0.2)
    s.close(); return out
def ask(c):
    try:
        r = pspool.ask(c)
        return r if isinstance(r, str) else "\n".join(map(str, r))
    except Exception as e: return "ERR " + repr(e)
def lvl(sec):
    with open(RD, "rb") as f:
        f.seek(0, 2); n = f.tell(); f.seek(max(0, n - 30000)); txt = f.read().decode(errors="replace")
    now = time.time(); v = []; i = []
    for ln in txt.splitlines()[1:]:
        p = ln.split()
        if len(p) == 3 and p[1] != "E":
            try:
                if float(p[0]) >= now - sec: v.append(float(p[1])); i.append(float(p[2]))
            except ValueError: pass
    if not i: return "no readings"
    m = sum(i) / len(i); sd = (sum((x - m) ** 2 for x in i) / len(i)) ** 0.5
    return "n %d  %.5f V  mean %+.1f nA  sd %.1f  min %+.0f  max %+.0f" % (len(i), sum(v) / len(v), m, sd, min(i), max(i))
def stats(tag):
    r = ask("acq stats")
    if tag is None: return
    keep = [l.strip() for l in r.splitlines() if "window" in l or "OUT+" in l or "IN0" in l]
    cur = [l.strip() for l in r.splitlines() if "I mean" in l][:1]
    for l in keep + cur: say("  ", tag, "|", l[:150])
def probe(tag):
    f = scpi("SYST:FAUL?")[0]; say(tag, "fault", f, scpi("*IDN?")[0][-22:])
    if not f.startswith("0"): say("ABORT: fault"); return False
    scpi("CURR 0.1", "VOLT 3.0", "OUTP ON"); say(tag, "k1 1 ->", ask("k1 1")[:60].replace("\n", " "))
    time.sleep(8); stats(None); time.sleep(8); stats(tag + " 3.0 V risen")
    say(tag, "3.0 V after a rise, last 4 s :", lvl(4))
    scpi("VOLT 8.0"); time.sleep(6); say(tag, "8.0 V, last 2 s             :", lvl(2))
    scpi("VOLT 3.0"); time.sleep(3); say(tag, "3.0 V 1-3 s after the fall   :", lvl(2))
    stats(None); time.sleep(8); stats(tag + " 3.0 V fallen")
    say(tag, "3.0 V 7-11 s after the fall  :", lvl(4))
    scpi("VOLT 2.0"); time.sleep(8); say(tag, "2.0 V 5-8 s after 3 > 2      :", lvl(3))
    scpi("OUTP OFF", "VOLT 0"); ask("k1 0"); say(tag, "off, fault", scpi("SYST:FAUL?")[0])
    return True
def korad(v):
    r = subprocess.run([LAB + r"\.venv\Scripts\python.exe", "tools/labctl.py", "set", "korad_ka3005ps", "output", v, "--confirmed"],
                       cwd=LAB, capture_output=True, text=True, timeout=25, creationflags=0x08000000,
                       stdin=subprocess.DEVNULL, env=dict(os.environ, PYTHONIOENCODING="utf-8"))
    say("korad output", v, "->", (r.stdout.strip() or r.stderr.strip())[-110:].replace("\n", " "))
    return r.returncode == 0
def main():
    if not probe("BEFORE"): return
    if not korad("false"): say("power cycle not done"); return
    time.sleep(4); korad("true"); t0 = time.time()
    while time.time() - t0 < 40:
        try:
            idn = scpi("*IDN?")[0]
            if idn: say("board answers %.1f s after power on:" % (time.time() - t0), idn[-22:]); break
        except OSError: time.sleep(0.5)
    while time.time() - t0 < 60:
        a = ask("k1 0")
        if a and not a.startswith("ERR"): say("console back %.1f s after power on" % (time.time() - t0)); break
        time.sleep(1)
    while time.time() - t0 < 22: time.sleep(0.5)
    probe("AFTER ")
if __name__ == "__main__": main()
