# zjump.py OUT.txt: the owner's spike of 04:57:54 (26.224). Relay closed, band on. Fast steps 1.05 -> 4.19 -> 5.6 -> 7.77 V,
# a pause, then 7.77 -> 11.98 V. Per jump: every reading of the first 0.8 s. Stops if a fault shows or the output is not on.
import socket,time,sys,threading
o=open(sys.argv[1],"w"); lg=open(sys.argv[1].replace(".txt",".log"),"w")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
def mk():
    s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); return s,s.makefile("rb")
sc,fs=mk(); cs,_=mk()
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
def cmd(x): cs.sendall((x+"\n").encode())
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S")); sc.sendall(b"SENS:APER 0.1\n")
cmd("CURR 0.1"); cmd("VOLT 1.05"); cmd("OUTP ON"); time.sleep(4)
v=q("MEAS?").split(",")
if float(v[0])<0.8: P("OUTPUT NOT ON, stopped: "+",".join(v)); cmd("OUTP OFF"); raise SystemExit(2)
def watch(secs,tag):
    t0=time.time(); r=[]
    while time.time()-t0<secs:
        v=q("MEAS?").split(",")
        if len(v)<3 or v[0].startswith("9.91"): continue
        r.append((time.time()-t0,float(v[0]),float(v[1])*1e9)); lg.write(f"{tag} {r[-1][0]:.2f} {r[-1][1]:.4f} {r[-1][2]:.0f}\n"); lg.flush()
    return r
try:
    for n,pause in enumerate([1.5,1.5,0.3,0.8,3.0,1.5,6.0,1.5]):
        cmd("VOLT 1.05"); watch(2.5,"rest")
        for vv,w in [(4.19,.6),(5.6,.2),(7.77,pause)]: cmd(f"VOLT {vv}"); watch(w,"pre")
        cmd("VOLT 11.98"); r=watch(1.2,f"jump{n}")
        w=max(r,key=lambda x:abs(x[2]))
        P(f"jump {n}, pause {pause:3.1f} s: "+" ".join(f"{i:+.0f}@{v:.2f}V" for t,v,i in r[:5])+f" | worst {w[2]:+.0f} nA at {w[0]:.2f} s")
finally:
    cmd("OUTP OFF"); cmd("VOLT 0"); time.sleep(.6); P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
