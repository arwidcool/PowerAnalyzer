# per frequency band: raw current, coherence with OUT+, what is left after the best linear use of OUT+, as nA and as uV on 45 uF
import numpy as np
S={}
for nm in ('T1','R1','Q1'):
    a=np.genfromtxt(f'D:/pio-build/raw/raw-{nm}.bin.ms.csv',delimiter=',',skip_header=1,usecols=(1,2,4)); n=len(a); v,g,r=a.T
    mv=np.where(np.abs(v[10:]-v[:-10])>40)[0]; ed=[i for k,i in enumerate(mv) if k==0 or i-mv[k-1]>50]+[n-300]
    for s,e in zip(ed[:-1],ed[1:]):
        if e-s<6000: continue
        q=slice(e-4100,e-100)
        if (g[q]!=0).any(): continue
        R,V=r[q],v[q]*1000; x=np.linspace(-1,1,4000); R=R-np.polyval(np.polyfit(x,R,2),x); V=V-np.polyval(np.polyfit(x,V,2),x)
        L=1000; w=np.hanning(L); 
        for i in range(0,3001,500):
            S.setdefault(round(v[q].mean()/1000,1),[]).append((np.fft.rfft(R[i:i+L]*w),np.fft.rfft(V[i:i+L]*w)))
f=np.fft.rfftfreq(1000,1e-3); nrm=2/(1000*np.sum(np.hanning(1000)**2))  # *fs handled: PSD per Hz
bands=[(2,5),(5,10),(10,20),(20,50),(50,100),(100,200),(200,300),(300,400),(400,500)]
print('band Hz   '+' '.join('%9d-%-4d'%b for b in bands)); print('cells: raw nA/rtHz | coh | left nA/rtHz (left as uV/rtHz) | V uV/rtHz | C uF')
for V0 in sorted(S):
    A=np.array(S[V0]); I,V=A[:,0],A[:,1]; out=[]
    for lo,hi in bands:
        k=(f>=lo)&(f<hi); jw=2j*np.pi*f[k]
        U=V[:,k]*jw*1e-3      # uV -> nA per uF
        Sii=np.mean(np.abs(I[:,k])**2); Suu=np.mean(np.abs(U)**2); Siu=np.mean(I[:,k]*np.conj(U))
        coh=abs(Siu)**2/(Sii*Suu); H=Siu/Suu; s=lambda p:np.sqrt(p*2/(1000*np.sum(np.hanning(1000)**2)))
        left=s(Sii*(1-coh)); vv=s(np.mean(np.abs(V[:,k])**2)); fm=np.sqrt(lo*hi)
        out.append('%4.0f %.2f %3.0f(%4.2f) %4.2f %3.0f%+3.0f'%(s(Sii),coh,left,left/(2*np.pi*fm*45e-3),vv,abs(H),np.degrees(np.angle(H))))
    print('%5.1f n%2d '%(V0,len(A))+' | '.join(out))
