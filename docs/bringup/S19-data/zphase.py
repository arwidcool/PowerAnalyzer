# zphase.py out.txt "step;step;...": network console (TCP 5024) + SCPI, nothing on the posts, 'cal dead 1' (hidden reading shown).
# steps: v<V> set voltage | o<s> relay open for s seconds | c<s> relay closed for s | l0 / l1 live zero learning off / on.
# Every MEAS? (SENS:APER 0.1) to out.log; per phase: 5 s means, then mean of the whole phase after its first 5 s and of its last 5 s.
import socket,time,sys,statistics as S
o=open(sys.argv[1],"w"); lg=open(sys.argv[1].replace(".txt",".log"),"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
cs=socket.create_connection(("192.168.0.104",5024),3); cs.settimeout(.05)
def con(x,w=.3):
    cs.sendall((x+"\r").encode()); b=b""; t=time.time()
    while time.time()-t<w:
        try: b+=cs.recv(4096)
        except socket.timeout: pass
    return " ".join(b.decode("ascii","replace").split())
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0)
for x in ["CURR 0.1","VOLT 0","OUTP ON"]: sc.sendall((x+"\n").encode()); time.sleep(.2)
time.sleep(1.5); sc.sendall(b"OUTP OFF\n"); time.sleep(.5); sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
T0=time.time(); V=[0.0]; TV=[time.time()]
def run(name,secs):
    t0=time.time(); r=[]; nxt=5
    while time.time()-t0<secs:
        v=q("MEAS?").split(",")
        if len(v)<3 or v[0].startswith("9.91E+37"): P("MEAS? gave "+",".join(v)); time.sleep(.2); continue
        t=time.time()-t0; r.append((t,float(v[1])*1e9)); lg.write(f"{time.time()-T0:.2f} {name} {t:.2f} {float(v[0]):.5f} {r[-1][1]:.1f}\n"); lg.flush()
        if t>=nxt:
            x=[i for tt,i in r if nxt-5<=tt<nxt]; P(f"{name} {nxt:3} s: {S.mean(x):+7.1f} nA"); nxt+=5
    a=[i for tt,i in r if tt>=min(5,secs/2)]; e=[i for tt,i in r if tt>=secs-5]
    zl=con("cal show zl",.5); i=zl.find("live low"); live=zl[i+9:].split()[0] if i>=0 else "?"
    P(f"PHASE {name}: {time.time()-TV[0]:.0f} s after the voltage step: mean after 5 s {S.mean(a):+7.1f} (n {len(a)}, sd {S.pstdev(a):.1f}), last 5 s {S.mean(e):+7.1f} nA, live zero {live}")
    f=q("SYST:FAUL?")
    if not f.startswith("0"): P("FAULT, readings from here invalid: "+f); return False
    return True
try:
    P(con("cal dead 1")); con("k1 0"); con("en lmr 1",1.0); con("en cos 1",.6)
    for s in sys.argv[2].split(";"):
        k,a=s[0],s[1:]
        if k=="v": con(f"vout {a}"); V[0]=float(a); TV[0]=time.time()
        elif k=="l": P(con(f"cal learn {a}"))
        elif k=="o":
            con("k1 0")
            if not run(f"open{V[0]:g}",float(a)): break
        elif k=="c":
            P("k1: "+con("k1 1")[-40:])
            if not run(f"closed{V[0]:g}",float(a)): break
    P(con("cal terms")[:200])
finally:
    con("cal dead 0"); con("cal learn 1")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?"))
