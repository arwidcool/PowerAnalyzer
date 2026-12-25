# capacitor charge estimate C*Vf + tau*x (x = current behind the same low-pass): noise of 0.1 s readings per tau and C, and what a load step does
import numpy as np
W=100
def dt(y,o=2): x=np.linspace(-1,1,len(y)); return y-np.polyval(np.polyfit(x,y,o),x)
def run(I,V,tau,C,thr):   # returns 0.1 s readings: mean(I) - d(charge)/T; over thr: count C*(V-Vf), restart both states
    k=1/tau; vf=V[:20].mean(); x=I[:20].mean(); q=0.; Q=np.empty(len(I))
    for i in range(len(I)):
        if abs(I[i]-x)>thr: q+=C*(V[i]-vf); vf=V[i]; x=I[i]
        else:
            a=k*(V[i]-vf); b=k*(I[i]-x); vf+=a; x+=b; q+=C*a+tau*b
        Q[i]=q
    n=len(I)//W; e=np.r_[0,Q[W-1:n*W:W]]; return I[:n*W].reshape(n,W).mean(1)-np.diff(e)/W
rows={}; keep=[]
P=[(8,44,1e9),(12,44,1e9),(16,44,1e9),(25,44,1e9),(12,40,1e9),(12,42,1e9),(12,46.5,1e9),(12,44,6.),(12,44,8.)]
for nm in ('T1','R1','Q1'):
    a=np.genfromtxt(f'D:/pio-build/raw/raw-{nm}.bin.ms.csv',delimiter=',',skip_header=1,usecols=(1,2,4)); v,g,r=a.T; n=len(a)
    mv=np.where(np.abs(v[10:]-v[:-10])>40)[0]; ed=[i for k,i in enumerate(mv) if k==0 or i-mv[k-1]>50]+[n-300]
    for s,e in zip(ed[:-1],ed[1:]):
        if e-s<6000: continue
        q=slice(e-4100,e-100)
        if (g[q]!=0).any(): continue
        R,V=r[q],(v[q]-v[q].mean())*1000; sg=(R-np.convolve(R,np.ones(25)/25,'same'))[50:-50].std()
        o=[sg]+[dt(run(R,V,t,C,th if th>1e8 else th*sg)[2:]).std() for t,C,th in P]
        rows.setdefault(round(v[q].mean()/1000),[]).append(o); keep.append((round(v[q].mean()/1000),R,V,sg))
print('   V  sd1ms | '+' '.join('t%g/C%g%s'%(t,C,'' if th>1e8 else '/%gs'%th) for t,C,th in P))
for V0 in sorted(rows): print('%4d %6.0f | '%(V0,np.mean([o[0] for o in rows[V0]]))+' '.join('%7.1f'%x for x in np.sqrt(np.mean(np.array(rows[V0])[:,1:]**2,0))))
# honest loads added to real records at 5 V: DUT current known, error of each reading
V0,R,V,sg=[k for k in keep if k[0]==5][0]; t=np.arange(4000); base=run(R,V,12,44,1e9)
print('load on a real 5 V record: worst and rms error against the true 0.1 s mean, nA; total charge error %')
for name,L in (('step +2 uA at 1.997 s',2000.*(t>=1997)),('step +20 uA at 1.997 s',2e4*(t>=1997)),('step +20 uA at 1.950 s',2e4*(t>=1950)),('5 ms pulse 100 uA every 210 ms',1e5*((t%210)<5)),('sine 5 uA 7 Hz',5000*np.sin(2*np.pi*7*t/1000))):
    tr=L[:4000].reshape(-1,W).mean(1); out=[]
    for nm2,f in (('now',None),('t8/6s',(8,44,6*sg)),('t12/6s',(12,44,6*sg)),('t12',(12,44,1e9))):
        if f is None:
            vf=V[0]; Vf=np.empty(4000)
            for i in range(4000): vf+=(V[i]-vf)/8.2; Vf[i]=vf
            y=(R+L).reshape(-1,W).mean(1)-40*np.diff(np.r_[V[0],Vf[W-1::W]])/W
        else: y=run(R+L,V,*f)
        er=(y-tr)[2:]; er=er-np.median(er); out.append('%s %6.0f %5.0f %+.2f%%'%(nm2,np.abs(er).max(),er.std(),100*er.sum()/max(1e-9,abs(tr[2:]).sum())))
    print('%-32s '%name+' | '.join(out))
