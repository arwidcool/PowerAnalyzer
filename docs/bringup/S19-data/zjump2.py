# zjump2.py OUT.txt N: N jumps 7.77 -> 11.98 V and back, relay closed, band on. Only commands here: the readings come from the
# live page's spool (every 0.11 s). Prints each jump's worst reading in its first 0.6 s as soon as it is over.
import socket,time,sys
o=open(sys.argv[1],"w"); N=int(sys.argv[2]); SP="D:/pio-build/tmp/spool/readings.log"
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
def cmd(x): sc.sendall((x+"\n").encode())
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S"))
cmd("CURR 0.1"); cmd("VOLT 7.77"); cmd("OUTP ON"); time.sleep(4)
if float(q("MEAS?").split(",")[0])<7: P("OUTPUT NOT ON, stopped"); cmd("OUTP OFF"); raise SystemExit(2)
f=open(SP); f.seek(0,2)
def rows():
    r=[]
    for l in f.read().splitlines():
        p=l.split()
        if len(p)==3 and float(p[1])>0.01: r.append((float(p[0]),float(p[1]),float(p[2])))
    return r
big=0
try:
    for n in range(N):
        pause=[1.5,0.8,2.5,1.5,0.4][n%5]
        cmd("VOLT 7.77"); time.sleep(pause); rows(); t0=time.time(); cmd("VOLT 11.98"); time.sleep(0.75)
        r=[x for x in rows() if x[0]>=t0-0.02 and x[0]<t0+0.6]
        if not r: P(f"jump {n}: no page readings"); continue
        w=max(r,key=lambda x:abs(x[2])); big+= abs(w[2])>100
        P(f"jump {n:2d} pause {pause:3.1f} s: worst {w[2]:+7.0f} nA at {w[1]:7.3f} V, {w[0]-t0:.2f} s | "+" ".join(f"{x[2]:+.0f}" for x in r))
finally:
    cmd("OUTP OFF"); cmd("VOLT 0"); time.sleep(.6); P(f"jumps over 100 nA: {big} of {N}"); P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
