# capacitor value without the bias of a noisy OUT+ reading (neighbouring ms as two independent readings), then what the leftover follows
import numpy as np
W=100; t=(np.arange(W)+.5)/W; w=6*t*(1-t); w/=w.sum(); e=np.arange(W+1)/W; dw=np.diff(6*e*(1-e)/W); A={}
for nm in ('T1','R1','Q1','O2','O3','P1'):
    a=np.genfromtxt(f'D:/pio-build/raw/raw-{nm}.bin.ms.csv',delimiter=',',skip_header=1,usecols=(1,2,4)); v,g,r=a.T; n=len(a)
    mv=np.where(np.abs(v[10:]-v[:-10])>40)[0]; ed=[i for k,i in enumerate(mv) if k==0 or i-mv[k-1]>50]+[n-300]
    for s,x in zip(ed[:-1],ed[1:]):
        if x-s<6000: continue
        q=slice(x-4100,x-100)
        if (g[q]!=0).any(): continue
        z=np.linspace(-1,1,4000); R=r[q]-np.polyval(np.polyfit(z,r[q],2),z); V=v[q]*1000; V=V-np.polyval(np.polyfit(z,V,1),z)
        for o in range(0,3901,50):
            i=R[o:o+W]@w; E=np.zeros(W);O=np.zeros(W)
            y=V[o:o+W]; ev=np.arange(0,W,2); od=ev+1
            da=-2*(dw[ev]@y[ev]); db=-2*(dw[od]@y[od]); A.setdefault(round(v[q].mean()/1000),[]).append((i,da,db))
print('   V   n   C now-style  C unbiased uF | left nA  corr left,i  left,dV')
for k in sorted(A):
    i,a,b=np.array(A[k]).T; d=(a+b)/2; Cb=(i@d)/(d@d); C=(i@a+i@b)/(2*(a@b)); l=i-C*d
    print('%4d %4d   %5.1f   %5.1f | %5.1f  %+.2f  %+.2f'%(k,len(i),Cb,C,l.std(),np.corrcoef(l,i)[0,1],np.corrcoef(l,d)[0,1]))
