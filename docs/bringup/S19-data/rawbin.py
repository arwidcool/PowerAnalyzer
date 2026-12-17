# every stream sample into 1 ms means with the board's own calibration lines: rawbin.py IN.npz OUT.npz ; columns ms, V, uA, share LOW/MID
import sys,numpy as np
L=2.5/65536; z=np.load(sys.argv[1]); c,f,ix,ev=z["c"],z["f"],z["i"],z["ev"]; ix=ix.astype(np.int64); i0=ix[0]; b=(ix-i0)//800; n=b[-1]+1; ok=(f&0x30)==0; ch=f&7
def mean(k,x): 
    s=np.bincount(b[k],x,minlength=n); m=np.bincount(b[k],minlength=n); return s/np.maximum(m,1),m
V,mv=mean(ok&(ch==3),c[ok&(ch==3)]*L/.153976*(1-685e-6)); I=np.zeros(n); M=np.zeros(n); S=[]
for k,g,gain,off in((0,4000.,1.024357,.128),(1,40.,.992929,15.439),(2,.4,.992689,2120.)):
    q=ok&(ch==k); x,m=mean(q,((c[q]*L-.05)/g*1e6)*gain+off*(0 if k==2 else 1)); I+=x*m; M+=m; S.append(m)
np.savez(sys.argv[2],V=V,I=I/np.maximum(M,1),low=S[0]/np.maximum(M,1),n=M,ev=np.array([((e[0]-i0)/800,e[1]) for e in ev])); print(n,"ms, samples used",int(M.sum()),"of",int((ch<3).sum()),"empty ms",int((M==0).sum()))
