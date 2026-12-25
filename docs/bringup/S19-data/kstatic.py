# board current against the Keithley at fixed voltages: kstatic.py OUT.txt SECONDS v1 v2 ...
import sys,socket,time,threading,subprocess,numpy as np
out,dw=sys.argv[1],float(sys.argv[2]); V=[float(x) for x in sys.argv[3:]]
PY=r"C:\Users\CIA\Documents\Lab Interface\.venv\Scripts\python.exe"; LD=r"C:\Users\CIA\Documents\Lab Interface"
def lab(*a):
    r=subprocess.run([PY,"tools/labctl.py",*a],cwd=LD,stdin=subprocess.DEVNULL,capture_output=True,text=True,timeout=20,creationflags=0x08000000); return (r.stdout+r.stderr).strip()
K="keithley_2000"; s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
c=lambda x:s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
o=open(out,"w",encoding="utf-8")
def p(*a): t=" ".join(str(x) for x in a); print(t,flush=True); o.write(t+"\n"); o.flush()
try:
    for a,v in (("function","DCI"),("range_dci","0.01"),("nplc_dci","5"),("filter_dci","false")): lab("set",K,a,v,"--confirmed")
    c("CURR 0.1"); c("VOLT 0"); c("SENS:APER 0.1"); c("OUTP ON")
    for v in V:
        c(f"VOLT {v}"); time.sleep(3); KR=[]; stop=[0]
        def kl():
            while not stop[0]:
                try: KR.append(float(lab("get",K,"fetch").splitlines()[-1].strip('"'))*1e6)
                except Exception: pass
        th=threading.Thread(target=kl,daemon=True); th.start(); B=[]; t=time.time()
        while time.time()-t<dw: r=q("MEAS?").split(","); B.append((float(r[0]),float(r[1])*1e6))
        stop[0]=1; th.join(25); b=np.array(B); k=np.array(KR)
        p(f"{v:5.2f} V: board {b[:,1].mean():+8.2f} uA sd {b[:,1].std():5.2f} (n {len(b)}, OUT+ {b[:,0].mean():.4f} sd {b[:,0].std()*1e6:.0f} uV) | Keithley {k.mean():8.2f} sd {k.std():.2f} (n {len(k)}) | diff {b[:,1].mean()-k.mean():+.2f}")
finally:
    c("OUTP OFF"); c("VOLT 0"); p("fault",q("SYST:FAUL?"),"keithley",lab("set",K,"function","DCV","--confirmed")[-10:])
