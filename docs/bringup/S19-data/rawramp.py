# charge counted during the last step of a rawcap.py file, per channel in force: rawramp.py FILE [MS_PER_LINE LINES]
import sys,numpy as np
L=2.5/65536; z=np.load(sys.argv[1]); c,f,ix,ev=z["c"],z["f"],z["i"],z["ev"]; st=float(sys.argv[2]) if len(sys.argv)>2 else 2; N=int(sys.argv[3]) if len(sys.argv)>3 else 12
a=int(ev[-1][0])-8000; m=ix>=a; C,F=c[m],f[m]; t=(ix[m]-a)/8e2; ok=(F&0x10)==0; k=ok&((F&7)==3); tv,V=t[k],C[k]*L/.153976; v0=V[:200].mean(); t0=tv[np.argmax(V>v0+.1)]
I=np.full(len(C),np.nan); z0=[]
for ch,g in((0,4000.),(1,40.),(2,.4)): k=ok&((F&7)==ch); I[k]=(C[k]*L-.05008)/g*1e3
s=0
for j in range(-1,N):
    w=(tv>=t0+j*st)&(tv<t0+(j+1)*st); q=(t>=t0+j*st)&(t<t0+(j+1)*st)&~np.isnan(I); ch=np.bincount(F[q]&7,minlength=3)[:3]; dv=(V[w][-20:].mean()-V[w][:20].mean())
    print(f" {j*st:6.1f} ms V {V[w][-20:].mean():8.4f}  47uF needs {47*dv/st:7.2f} mA  read {I[q].mean():7.2f} mA  LOW/MID/HIGH {ch*100//max(1,ch.sum())} %  full-scale {int((F[q]&0x20>0).sum())}")
