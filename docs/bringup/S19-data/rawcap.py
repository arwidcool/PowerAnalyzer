# Every sample over Ethernet, relay open: LOW/MID/HIGH code, flag per sample, saved to D:. rawcap.py OUT.npz V:SECONDS ...
import socket,sys,threading,time,serial,numpy as np
import os; RNG=os.environ.get("RNG","auto")
ip="192.168.0.104"; steps=[(float(a.split(":")[0]),float(a.split(":")[1])) for a in sys.argv[2:]]
p=serial.Serial("COM17",921600,timeout=.05)
def con(x,w=.25): p.reset_input_buffer(); p.write((x+"\r").encode()); time.sleep(w); return " ".join(p.read(3000).decode("utf-8","replace").split())
def note(t): open("D:/pio-build/tmp/now.txt","w").write(t)
raw=bytearray(); stop=False; ev=[]
def rx():
    s=socket.create_connection((ip,5026),3); s.settimeout(1)
    while not stop:
        try: raw.extend(s.recv(1<<18))
        except socket.timeout: pass
    s.close()
try:
    for c in ("clear","vout 0","k1 0","range "+RNG,"iset ma "+os.environ.get("ISET","100")): con(c)
    con("en lmr 1",.7); print(con("en cos 1",1.2)[-60:]); v0,d0=steps[0]; p.write(f"vout {v0}\r".encode()); time.sleep(8)
    th=threading.Thread(target=rx); th.start(); time.sleep(1.5)
    for v,d in steps:
        note(f"Raw stream, {v:g} V"); ev.append((len(raw),v)); p.write(f"vout {v}\r".encode()); T=time.time(); [ (time.sleep(.03), p.reset_input_buffer(), p.write((x+"\r").encode()), time.sleep(.02), print("  +%d ms"%((time.time()-T)*1e3), " ".join(p.read(p.in_waiting).decode("utf-8","replace").split())[:420])) for x in os.environ.get("ASK","").split(",") if x and v==steps[-1][0]]; time.sleep(d); print(f"{v} V  {len(raw)/1e6:.1f} MB",flush=True)
    stop=True; th.join()
finally:
    stop=True
    for c in ("vout 0","en cos 0","en lmr 0"): con(c)
    print(con("faults",.3)[:120]); note("Done, output off")
C=[];F=[];P=[];B=[]; i=raw.find(b"PAS1"); nxt=None; lost=0
while i+64<=len(raw):
    if raw[i:i+4]!=b"PAS1": raise SystemExit("frame lost at %d"%i)
    fb=int(np.frombuffer(raw,"<u4",1,i+8)[0]); first=int(np.frombuffer(raw,"<u4",1,i+20)[0]); n=int(np.frombuffer(raw,"<u2",1,i+24)[0])
    if i+fb>len(raw): break
    if n:
        if nxt is not None and first!=nxt: lost+=(first-nxt)&0xffffffff
        nxt=(first+n)&0xffffffff; C.append(np.frombuffer(raw,"<u2",n,i+64).copy()); F.append(np.frombuffer(raw,"u1",n,i+64+2*n).copy()); P.append(first+np.arange(n)); B.append(i)
    i+=fb
P=np.concatenate(P); e=[(int(P[min(len(P)-1,sum(len(x) for x in C[:np.searchsorted(B,b)]))]),v) for b,v in ev]
np.savez(sys.argv[1],c=np.concatenate(C),f=np.concatenate(F),i=P,ev=np.array(e)); print(len(P),"samples, lost",lost,"events",e)
