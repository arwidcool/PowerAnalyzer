# phase.py cap.bin: IN3 and IN0 are sampled 1.25 us apart. The phase between them at a line tells a real low frequency from a folded one.
import numpy as np, struct, sys
b=open(sys.argv[1],'rb').read(); skip=float(sys.argv[2]) if len(sys.argv)>2 else 1.0
i=0;idx=0;I=[];C=[];F=[]
while i+64<=len(b):
    if b[i:i+4]!=b'PAS1': i+=1; continue
    fb=struct.unpack_from('<I',b,i+8)[0]
    if fb<64 or fb>65536: i+=4; continue
    if i+fb>len(b): break
    n=struct.unpack_from('<H',b,i+24)[0]; gap=struct.unpack_from('<I',b,i+28)[0]; co,fo=struct.unpack_from('<2I',b,i+52)
    if n:
        idx+=gap; I.append(np.arange(idx,idx+n)); C.append(np.frombuffer(b,'<u2',n,i+co)); F.append(np.frombuffer(b,'u1',n,i+fo)); idx+=n
    i+=fb
I=np.concatenate(I);C=np.concatenate(C)*2.5e6/65536;F=np.concatenate(F)
a=int(skip*8e5); N=1<<18
g=np.full(2*N,np.nan); ch=np.full(2*N,9)
m=(I>=a)&(I<a+2*N)&(((F>>4)&3)==0); g[I[m]-a]=C[m]; ch[I[m]-a]=F[m]&7
p3=int(np.nanargmax([np.mean(ch[k::2]==3) for k in (0,1)])); x3=g[p3::2].copy(); x0=g[1-p3::2].copy()
x3[ch[p3::2]!=3]=np.nan; x0[ch[1-p3::2]!=0]=np.nan
def fill(x):
    k=np.isnan(x); print('missing',k.sum(),end=' '); x[k]=np.interp(np.flatnonzero(k),np.flatnonzero(~k),x[~k]); return x-x.mean()
x3=fill(x3);x0=fill(x0); dt=(1.25e-6 if p3==0 else -1.25e-6)
w=np.hanning(N);f=np.fft.rfftfreq(N,2.5e-6);A=np.fft.rfft(x3*w);B=np.fft.rfft(x0*w);k=2/w.sum()
print('\nIN0 sample is %+.2f us from IN3'%(dt*1e6)); band=(f>4000)&(f<10000); f0=f[band][np.argmax(np.abs(A[band]))]
print('line %.1f Hz'%f0)
for h in range(1,13):
    q=np.abs(f-h*f0)<150*1+20*h; j=np.flatnonzero(q)[np.argmax(np.abs(A[q])*np.abs(B[q]))]
    S=np.sum(B[j-2:j+3]*np.conj(A[j-2:j+3])); ph=np.degrees(np.angle(S)); r=360*f[j]*dt
    print('h%-2d %8.1f Hz  IN3 %6.1f uV  IN0 %6.1f uV  phase IN0-IN3 %+7.1f, sampling offset alone gives %+5.1f, left %+7.1f deg'%(h,f[j],abs(A[j])*k,abs(B[j])*k,ph,r,(ph-r+180)%360-180))
T=4e5/f0
# mean shape over one period, by phase
e=[(np.arange(N)[:20000]/T)%1]
for nm,x in (('IN3',x3),('IN0',x0)):
    s=[x[:8000][(np.arange(8000)/T%1*30).astype(int)==q].mean() for q in range(30)]
    print(nm,'shape over one period:',' '.join('%+5.0f'%v for v in s))
np.save(sys.argv[1]+'.x3.npy',x3[:4000])
print('IN3 180 samples:',' '.join('%d'%v for v in x3[:180]))
