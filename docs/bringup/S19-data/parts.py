# per frame: OUT+, raw LOW current, the unit's correction. parts.py NAME -> parts-NAME.npy (t s, V, raw nA, corr nA, valid LOW share)
import numpy as np,sys
n=sys.argv[1]; b=np.memmap(f"D:/pio-build/raw/raw-{n if "-" in n else n+"-1223"}.bin",np.uint8,"r"); k=len(b)//6232; b=b[:k*6232].reshape(k,6232); O=[]
for a in range(0,k,3000):
    q=np.array(b[a:a+3000]); h=q[:,:88].copy().view("<u4"); F=q[:,4184:]; c=q[:,88:4184].copy().view("<u2").astype(np.float32); ok=(F>>4&3)==0; L=((F&7)==0)&ok; V=((F&7)==3)&ok
    nl=L.sum(1); nv=V.sum(1); raw=((np.where(L,c,0).sum(1)/np.maximum(nl,1))*38.147-50080)*.25*1.024357; v=np.where(V,c,0).sum(1)/np.maximum(nv,1)*38.147e-6/.153976
    O.append(np.c_[(h[:,5].astype(np.int64)-0)/8e5,v,raw,h[:,15].astype(np.int32),nl/1024.])
np.save(f"parts-{n}.npy",np.concatenate(O))
