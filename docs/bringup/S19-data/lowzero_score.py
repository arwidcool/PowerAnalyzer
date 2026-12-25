"""lowzero_score.py zl.txt NAME.. [--write]: the LOW zero targets (notes/lowzero-targets.json) from raw 400 kSPS records.
fwread.exe runs the flashed CapLogic / CreepLogic / CapRead over the record (every sample, 1 ms means) and gives every 0.1 s reading.
Counted: every stop with the relay closed. OUTP ON to 1.6 s after it and OUTP OFF onwards are not readings of the output (relay open).
--write: .claude/lowzero-result.json for the gate, only for records made after the build on the board. load_error_pct needs a real load:
it comes from lowzero-load.json when that test was run, else it is left out and the gate says so."""
import json,os,re,subprocess,sys,time
import numpy as np
SMU=os.path.abspath(os.path.join(os.path.dirname(__file__),"../../../..")); J="D:/pio-build/jfit/"
def boardzero(n):
    """auto-zero + learned zero of LOW as the board printed them during the record (con.txt). AZ=<nA> in the environment for older records."""
    f="D:/pio-build/raw/raw-%s.bin.con.txt"%n; t=open(f,errors="replace").read() if os.path.exists(f) else ""
    a=[int(x) for x in re.findall(r"auto-zero: low (-?\d+) nA",t)]; l=[int(x) for x in re.findall(r"live low (-?\d+) ",t)]
    if not a:
        if "AZ" not in os.environ: raise SystemExit(n+": no auto-zero in the record, give AZ=<nA>")
        a=[int(os.environ["AZ"])]; print(n,"auto-zero from AZ:",a[0])
    else: print(n,"auto-zero",min(a),"to",max(a),"learned",(min(l),max(l)) if l else "none")
    q=re.findall(r"low line (-?\d+) nA at 7 V, (-?\d+) nA/V x 10, with auto-zero (-?\d+)",t)   # ZeroSweep: with a line the auto-zero of its own time counts
    if q and any(int(x) for x in q[-1]): A,B,Z=map(int,q[-1]); print(n,"line",A,"nA at 7 V,",B/10,"nA/V, with auto-zero",Z); return Z+A+(l[-1] if l else 0),B/10
    return a[-1]+(l[-1] if l else 0),0.
def readings(n,zl):
    o=J+"lz-%s.csv"%n; m="D:/pio-build/raw/raw-%s.bin"%n
    r=subprocess.run([J+"fwread.exe","D:/pio-build/capnl2/pre-%s.csv"%n,m+".ms.csv",zl,"24357","128",o],creationflags=0x08000000,timeout=120)
    if r.returncode: raise SystemExit("fwread failed on "+n)
    d=np.genfromtxt(o,delimiter=","); on=[];a=None
    for l in open(m+".ev"):
        t,_,k,*x=l.split(); x=" ".join(x)
        if x=="OUTP ON": a=float(t)+1.6
        elif x=="OUTP OFF" and a is not None: on.append((a,float(t)));a=None
    if a is not None: on.append((a,1e9))
    k=np.zeros(len(d),bool)
    for p,q in on: k|=(d[:,0]-.1>=p)&(d[:,0]<=q)
    d=d[k]; z,s=boardzero(n); d[:,4]-=z+s*(d[:,1]-7); return d
def score(D):
    S={k:[] for k in ("peak_any","mean_from_1s","mean_from_3s","drift","noise","blind_ms")}; A=[]
    for n,d in D:
        for s in np.unique(d[:,3]):
            k=d[d[:,3]==s]; y=k[:,4]; age=k[:,2]; ok=np.isfinite(y); V=float(np.median(k[-3:,1])); w=(n,int(s),round(V,3))
            S["blind_ms"].append((float((~ok).sum()*100+(100-np.minimum(100,k[ok,5])).sum()),)+w)
            A+=[(a,v,V) for a,v in zip(age[ok],y[ok])]
            if ok.any(): S["peak_any"].append((float(np.nanmax(np.abs(y))),)+w)
            z=y[(age>=1)&ok]; S["mean_from_1s"]+=[(abs(float(z[j:j+10].mean())),)+w for j in range(len(z)-9)]
            z=y[(age>=3)&ok]; m=[float(z[j:j+20].mean()) for j in range(len(z)-19)]
            S["mean_from_3s"]+=[(abs(x),)+w for x in m]
            if len(m)>=20: S["drift"].append((abs(m[-1]-m[0]),)+w)
            if len(z)>=20: t=np.arange(len(z)); S["noise"].append((float(np.std(z-np.polyval(np.polyfit(t,z,1),t))),)+w)
    return S,np.array(A)
def show(S,A,T):
    for k,q in S.items():
        if not q: print("%-13s no stop long enough"%k); continue
        v=np.array([x[0] for x in q]); w=max(q); L=T[k]["limit"]
        print("%-13s worst %7.1f  limit %3g  %s | median %.1f, 90 %% %.1f, within the limit %.0f %% | worst at %.3f V, %s stop %d"%(k,w[0],L,"PASS" if w[0]<=L else "FAIL",np.median(v),np.percentile(v,90),100*np.mean(v<=L),w[3],w[1],w[2]))
    G=((0,.1),(.1,.2),(.2,.3),(.3,.5),(.5,1),(1,2),(2,3),(3,5),(5,999)); print("rms/worst nA, s after the move: "+" ".join("%g-%g"%g for g in G))
    for lo,hi in ((0,.3),(.3,1),(1,3.2),(3.2,3.4),(3.4,6),(6,16)):
        b=A[(A[:,2]>=lo)&(A[:,2]<hi)]; o=[]
        for p,q in G:
            k=b[(b[:,0]>=p-.001)&(b[:,0]<q-.001),1]; o.append("%5.0f/%-5.0f"%(np.sqrt(np.mean(k**2)),np.abs(k).max()) if len(k) else "    -      ")
        print("%4.1f-%4.1f V "%(lo,hi)+" ".join(o))
if __name__=="__main__":
    a=[x for x in sys.argv[1:] if x!="--write"]; T=json.load(open(SMU+"/notes/lowzero-targets.json",encoding="utf-8")); D=[(n,readings(n,a[0])) for n in a[1:]]
    if not os.path.basename(a[0]).startswith('zcb-'): raise SystemExit('REFUSED: the replay looks up the zero in the calibrated volts, give a zcb-* curve')
    for n,d in D: print("==",n); S,A=score([(n,d)]); show(S,A,T)
    if len(D)>1: print("== ALL"); S,A=score(D); show(S,A,T)
    if "--write" in sys.argv:
        v={k:round(max(q)[0],1) for k,q in S.items() if q}; v["runs"]=len(D); f=SMU+"/.claude/lowzero-load.json"
        if os.path.exists(f): v["load_error_pct"]=json.load(open(f))["load_error_pct"]
        json.dump({"time":time.time(),"source":"board-raw","records":a[1:],"values":v},open(SMU+"/.claude/lowzero-result.json","w"),indent=1); print("written:",v)
