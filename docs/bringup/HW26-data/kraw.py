# Desktop side of kraw_lab.py: the Keithley directly, the lab server's connection released meanwhile.
import asyncio, subprocess, sys, time, websockets, json
from klab import Lab
SSH = ["ssh", "-i", "C:/Users/CIA/.ssh/id_ed25519_lab", "-o", "BatchMode=yes", "-o", "ServerAliveInterval=10", "lab@192.168.0.109"]
def server(op):
    async def f():
        k = await Lab().open(); r = await k.call(op, inst="keithley_2000"); await k.ws.close(); return r
    return asyncio.run(f())
class K:
    def __init__(s, port="COM11"):
        server("disconnect"); time.sleep(.5)
        s.p = subprocess.Popen(SSH + ["python", "-u", r"C:\Users\Lab\keithley\kraw_lab.py", port], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1, creationflags=subprocess.CREATE_NO_WINDOW)
        r = s.p.stdout.readline().strip()
        if r != "READY": raise RuntimeError("Keithley port: " + r)
    def __call__(s, c):
        s.p.stdin.write(c + "\n"); s.p.stdin.flush(); r = s.p.stdout.readline().strip()
        if r in ("", "TIMEOUT"): raise RuntimeError(f"Keithley: no answer to {c}")
        return r
    def setup(s, rng, nplc, n):
        for c in (":ABOR", ":INIT:CONT OFF", ":ABOR", ":FUNC 'VOLT:DC'", ":SENS:VOLT:DC:AVER:STAT 0", f":SENS:VOLT:DC:RANG {rng}", f":SENS:VOLT:DC:NPLC {nplc}", ":SYST:AZER:STAT 0", ":TRIG:SOUR IMM", ":TRIG:COUN 1", ":TRIG:DEL 0", ":FORM:ELEM READ", ":FORM:DATA ASC", ":TRAC:FEED:CONT NEV", ":TRAC:CLE", f":TRAC:POIN {n}", f":SAMP:COUN {n}", ":TRAC:FEED SENS"): s(c)
        s("*OPC?"); return s.err()
    def err(s):
        r = []
        while not (e := s(":SYST:ERR?")).lstrip("+").startswith("0,"): r.append(e)
        return r
    def zero(s): s(":SYST:AZER:STAT 1"); s(":SYST:AZER:STAT 0"); s("*OPC?")
    def start(s): s(":TRAC:CLE"); s(":TRAC:FEED:CONT NEXT"); t = time.perf_counter(); s(":INIT"); return t, time.perf_counter()
    def data(s): return [float(x) for x in s(":TRAC:DATA?").split(",")]
    def close(s):
        try:
            for c in (":ABOR", ":TRAC:FEED:CONT NEV", ":TRAC:FEED NONE", ":TRAC:CLE", ":SAMP:COUN 1", ":SENS:VOLT:DC:NPLC 1", ":SENS:VOLT:DC:RANG:AUTO 1", ":SENS:VOLT:DC:AVER:STAT 0", ":SYST:AZER:STAT 1", ":TRIG:COUN INF", ":TRIG:DEL:AUTO 1", ":INIT:CONT ON", ":ABOR"): s(c)
            print("Keithley errors:", s.err(), "filter", s(":SENS:VOLT:DC:AVER:STAT?"), flush=True)
        finally:
            s.p.stdin.close(); s.p.wait(10); time.sleep(.5); print("server:", str(server("connect"))[:80], flush=True)
