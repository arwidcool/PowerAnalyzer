# zstill.py OUT.txt V nf,nf,...: noise of 0.1 s readings at V volts, relay open ('cal dead 1'), per 'cal still <nF>' setting.
# Noise = sd of the difference of neighbouring readings / sqrt(2), so the slow soak drift does not count. Two rounds.
import os,socket,time,sys,statistics as S
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import pspool
o=open(sys.argv[1],"a"); V=float(sys.argv[2]); NF=sys.argv[3].split(",")
def P(s): print(s,flush=True); o.write(s+"\n"); o.flush()
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
def con(x,w=.3): pspool.con(x); time.sleep(w)
f0=q("SYST:FAUL?")
if not f0.startswith("0"): P("FAULT BEFORE TEST, stopped: "+f0); raise SystemExit(1)
P("faults before: "+f0+"  "+time.strftime("%H:%M:%S")+f"  {V:g} V, relay open")
sc.sendall(b"SENS:APER 0.1\n"); time.sleep(.2)
try:
    con("cal dead 1"); con("cal learn 0"); con("k1 0"); con("en lmr 1",1.0); con("en cos 1",.6); con(f"vout {V:g}"); time.sleep(25)
    for rnd in (1,2):
        for nf in NF:
            con(f"cal still {nf}",.8); r=[]; t0=time.time()
            while time.time()-t0<10:
                v=q("MEAS?").split(",")
                if len(v)>=3 and not v[0].startswith("9.91"): r.append(float(v[1])*1e9)
            d=[b-a for a,b in zip(r,r[1:])]
            P(f"round {rnd} still {nf:>6} nF: noise {S.pstdev(d)/1.414:6.1f} nA per 0.1 s reading, mean {S.mean(r):+7.1f}, n {len(r)}")
finally:
    con("cal still 40000"); con("cal dead 0"); con("cal learn 1")
    for x in ["vout 0","en cos 0","en lmr 0","k1 0"]: con(x)
    time.sleep(.5); P("fault "+q("SYST:FAUL?")+"  OUTP? "+q("OUTP?")+"  "+time.strftime("%H:%M:%S"))
