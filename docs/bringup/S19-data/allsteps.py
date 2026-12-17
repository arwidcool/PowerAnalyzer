# every step between any two voltages, relay closed, worst reading against rest: allsteps.py OUT.csv APER DWELL [seed part parts] [no_relay]
import sys,os,socket,time,random,csv,numpy as np
out,ap,dw=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]); part,parts=(int(sys.argv[4]),int(sys.argv[5])) if len(sys.argv)>5 else (0,1)
L=[0,.5]+list(range(1,16))+[15.2]
# one walk over all ordered pairs (Euler tour), so each step is done once
import itertools
adj={v:[w for w in L if w!=v] for v in L}; rnd=random.Random(7)
for v in adj: rnd.shuffle(adj[v])
st=[0]; tour=[]
while st:
    if adj[st[-1]]: st.append(adj[st[-1]].pop())
    else: tour.append(st.pop())
tour=tour[::-1]; n=len(tour)-1; a=n*part//parts; b=n*(part+1)//parts; tour=tour[a:b+1]
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
c=lambda x:s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
W=csv.writer(open(out,"w",newline="")); W.writerow("from to t_ms uA V".split()); res=[]; T0=time.time()
try:
    c("CURR 0.1"); c("VOLT 0"); c(f"SENS:APER {ap}"); c("OUTP ON"); time.sleep(1); c(f"VOLT {tour[0]}"); time.sleep(3)
    NR="norelay" in sys.argv
    if NR:   # relay open, LDO and buck on by hand: only the board's own capacitor on OUT+ (as rawcap.py)
        import serial; sp=serial.Serial("COM17",921600,timeout=.2)
        for cmd,w in (("OUTP OFF",0),):
            c(cmd)
        for cmd,w in (("k1 0",.3),("en lmr 1",.8),("en cos 1",1.3),(f"vout {tour[0]}",3)):
            sp.write((cmd+"\r").encode()); time.sleep(w)
        print("relay open:",sp.read(2000).decode("utf-8","replace").strip()[-90:])
    z=q("SYST:FAUL?"); v=q("MEAS?"); print("start",z,v)
    if not z.startswith("0") or (q("OUTP?")!="1" and not NR): raise SystemExit("output not on")
    for x,y in zip(tour,tour[1:]):
        (sp.write(f"vout {y}\r".encode()) if NR else c(f"VOLT {y}")); t0=time.time(); R=[]
        while time.time()-t0<dw:
            v=q("MEAS?").split(","); R.append(((time.time()-t0)*1e3,float(v[1])*1e6,float(v[0]))); W.writerow([x,y,*[f"{z:.3f}" for z in R[-1]]])
        rest=np.median([r[1] for r in R[-max(3,len(R)//4):]]); w=max(R[1:],key=lambda r:abs(r[1]-rest)); res.append((abs(w[1]-rest),w[1]-rest,x,y,w[0],rest))
        if len(res)%10==0 and not q('SYST:FAUL?').startswith('0'): print('FAULT at',x,y); break
        if time.time()-T0>280: print("stopped at 280 s"); break
        if len(res)%40==0: print(len(res),"steps, fault",q("SYST:FAUL?"),"worst so far %.2f"%max(r[0] for r in res),flush=True)
finally:
    if NR:
        for cmd in ("vout 0","en cos 0","en lmr 0"): sp.write((cmd+"\r").encode()); time.sleep(.4)
    c("OUTP OFF"); c("VOLT 0"); c("SENS:APER 0.1"); print("fault",q("SYST:FAUL?"))
e=np.array([r[0] for r in res]); print(len(e),"steps, over 0.5:",(e>.5).sum(),"over 1:",(e>1).sum(),"over 2:",(e>2).sum(),"median %.2f p90 %.2f max %.2f"%(np.median(e),np.percentile(e,90),e.max()))
for r in sorted(res,reverse=True)[:14]: print(f"  {r[2]:>5} > {r[3]:>5}: {r[1]:+.2f} uA at {r[4]:.0f} ms, rest {r[5]:+.2f}")
