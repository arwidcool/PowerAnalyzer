# board current against the Keithley in series with the load, on voltage steps: ktrue.py OUT.csv DWELL v0 v1 v2 ...
import sys,socket,time,threading,subprocess,csv,numpy as np
out,dw=sys.argv[1],float(sys.argv[2]); V=[float(x) for x in sys.argv[3:]]
PY=r"C:\Users\CIA\Documents\Lab Interface\.venv\Scripts\python.exe"; LD=r"C:\Users\CIA\Documents\Lab Interface"
def lab(*a):
    r=subprocess.run([PY,"tools/labctl.py",*a],cwd=LD,stdin=subprocess.DEVNULL,capture_output=True,text=True,timeout=20,creationflags=0x08000000); return (r.stdout+r.stderr).strip()
K="keithley_2000"; s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
c=lambda x:s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
KR=[]; stop=False; T0=time.time()
def kloop():
    while not stop:
        t=time.time(); v=lab("get",K,"fetch").splitlines()[-1]
        try: KR.append(((t+time.time())/2-T0,float(v.strip('"'))*1e6))
        except ValueError: pass
BR=[]; W=csv.writer(open(out,"w",newline="")); W.writerow("src t_s uA step".split())
try:
    for a,v in (("function","DCI"),("range_dci","0.01"),("nplc_dci","5"),("filter_dci","false")): print(a,lab("set",K,a,v,"--confirmed")[-40:])
    time.sleep(1.5); print("keithley",lab("get",K,"fetch")[-30:])
    c("CURR 0.1"); c("VOLT 0"); c("SENS:APER 0.1"); c("OUTP ON"); c(f"VOLT {V[0]}"); time.sleep(3)
    th=threading.Thread(target=kloop,daemon=True); th.start(); st=0
    for v in V[1:]:
        st+=1; c(f"VOLT {v}"); t1=time.time()
        while time.time()-t1<dw:
            r=q("MEAS?").split(","); t=time.time()-T0-0.05; BR.append((t,float(r[1])*1e6,st))
    stop=True; th.join(25)
finally:
    c("OUTP OFF"); c("VOLT 0"); print("fault",q("SYST:FAUL?")); print("keithley back to DCV",lab("set",K,"function","DCV","--confirmed")[-20:])
for t,i,st in BR: W.writerow(["b",f"{t:.3f}",f"{i:.3f}",st])
for t,i in KR: W.writerow(["k",f"{t:.3f}",f"{i:.3f}",""])
b=np.array(BR); k=np.array(KR); print(len(b),"board,",len(k),"Keithley readings")
d=[]
for t,i in k:
    m=np.abs(b[:,0]-t)<0.06
    if m.any(): d.append((t,np.mean(b[m,1])-i,i,int(b[m,2][0])))
d=np.array(d); print("board - Keithley, uA: median %+.2f, p90 |%.2f|, max |%.2f|"%(np.median(d[:,1]),np.percentile(abs(d[:,1]),90),abs(d[:,1]).max()))
for st in range(1,len(V)):
    x=d[d[:,3]==st]
    if len(x): print(f"{V[st-1]:>5}>{V[st]:<5} "+" ".join(f"{(t-b[b[:,2]==st][0,0]):.1f}s:{e:+.2f}({i:.1f})" for t,e,i,_ in x))
