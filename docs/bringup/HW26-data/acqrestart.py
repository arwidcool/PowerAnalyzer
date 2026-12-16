# restart.py <rounds>: stop and start sampling while OUT+ ramps and the range changes. 12-16
import re,sys,time,serial
s=serial.Serial("COM17",921600,timeout=.005)
def cmd(c,w=.15):
    s.reset_input_buffer(); s.write((c+"\r").encode()); t=time.perf_counter(); b=b""
    while time.perf_counter()-t<w: b+=s.read(4096)
    return b.decode("utf-8","replace")
n=int(sys.argv[1]); bad=0; t0=time.time()
for c in ("clear","vout 0","k1 0","iset ma 1000","range auto"): cmd(c)
cmd("range extend 1",.4); cmd("en lmr 1",.6); r=cmd("en cos 1",1.0)
if "LDO on" not in r: print("NOT VALID",repr(r[-200:])); sys.exit(1)
for k in range(n):
    r=cmd("acq start",.12)
    s.write(b"vout 5.4\r" if k%2 else b"vout 4.6\r"); time.sleep((k%40)*25e-6); s.write(b"acq stop\r"); time.sleep(.06)
    r+=cmd("",.05)
    if "ACQ STOP" in r or "PowerAnalyzer SMU" in r or not r.strip():
        bad+=1; print(f"round {k}: {r[-200:]!r}",flush=True)
        if bad>3: break
    if k%100==99: print(k+1,"rounds, bad",bad,f"{time.time()-t0:.0f} s",flush=True)
cmd("acq start",.3)
for c,w in (("acq",.4),("spi",.3),("range extend",.4),("vout 0",.6),("acq stop",.3),("en cos 0",.3),("en lmr 0",.3),("faults",.3)): print(f"[{c}]"," ".join(cmd(c,w).split())[:330],flush=True)
# low pump: the LDO must refuse
for c,w in (("pump test 1",.4),("pump 0",.6),("en lmr 1",.6),("en cos 1",1.2),("en cos 0",.2),("en lmr 0",.3),("pump test 0",.4),("pump 0",.3),("clear",.2)): print(f"[{c}]"," ".join(cmd(c,w).split())[:260],flush=True)
print("RESTART DONE, bad",bad)
