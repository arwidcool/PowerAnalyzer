"""appscore.py NAME.. : the LOW zero targets on the readings the app shows (every raw sample, the corrections the unit sent, app/crates/pa-dsp/examples/tenth.rs).
Stops and ages come from lowzero_score.py's replay of the same record. No level, line or curve is taken off here."""
import sys,os,json,contextlib,io
import numpy as np
import lowzero_score as L
def app(n):
    with contextlib.redirect_stdout(io.StringIO()): d=L.readings(n,"zcb-26385.txt")
    a=np.genfromtxt("D:/pio-build/tmp/tenth-%s.csv"%n.replace("-1222",""),delimiter=",")
    k=np.clip(np.rint(d[:,0]*10).astype(int)-1,0,len(a)-1); e=d.copy(); w=a[k]
    q=(d[:,2]>.5); print(n,"voltage of the two decoders apart, settled: worst %.1f mV"%(1e3*np.nanmax(abs(w[q,1]-d[q,1])))); r=d[:,4].copy()
    e[:,4]=np.where(w[:,3]>0,w[:,2],np.nan); e[:,5]=w[:,3]/400
    m=d[:,2]>1; x=e[m,4]-r[m]; print("   app less replay from 1 s: median %.1f, spread %.1f nA"%(np.nanmedian(x),1.48*np.nanmedian(abs(x-np.nanmedian(x))))); return e
if __name__=="__main__":
    T=json.load(open(L.SMU+"/notes/lowzero-targets.json",encoding="utf-8")); D=[(n,app(n)) for n in sys.argv[1:]]
    S,A=L.score(D); L.show(S,A,T)
    print("peak without the first 0.1 s, uA: worst %.2f, median of stops"%(max(np.nanmax(abs(d[d[:,2]>.1,4])) for _,d in D)/1000))
    P=[]
    for n,d in D:
        pv=None
        for s in np.unique(d[:,3]):
            k=d[d[:,3]==s]; v=np.median(k[-3:,1]); 
            if pv is not None and np.isfinite(k[:,4]).any(): P.append((v-pv,np.nanmax(abs(k[:,4]))/1000,v))
            pv=v
    P=np.array(P); print("peak of a stop by move, uA: median, worst, stops")
    for a,b in ((-16,-5),(-5,-1.25),(-1.25,-.02),(.02,1.25),(1.25,5),(5,16)):
        m=(P[:,0]>=a)&(P[:,0]<b)
        if m.any(): print("  %6.2f to %6.2f V  %8.2f %8.2f  %d"%(a,b,np.median(P[m,1]),P[m,1].max(),m.sum()))
