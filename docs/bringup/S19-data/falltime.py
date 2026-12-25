import numpy as np
b=np.memmap("D:/pio-build/raw/raw-FS4-1223.bin",np.uint8,"r"); k=len(b)//6232; b=b[:k*6232].reshape(k,6232); F=b[:,4184:]; c=b[:,88:4184].copy().view("<u2"); m=((F&7)==3)&((F>>4&3)==0); v=(np.where(m,c,0).sum(1)/np.maximum(m.sum(1),1))*38.147e-6/.153976; t=np.arange(k)*2048/8e5
d=np.flatnonzero((v[:-1]>14.9)&(v[1:]<=14.9))
for i in d:
    j=i+np.flatnonzero(v[i:]<1.05)[:1]
    if len(j) and t[j[0]]-t[i]<2.5: print("15 to 1 V: %.2f s of samples, about %.2f s with the pauses"%(t[j[0]]-t[i],(t[j[0]]-t[i])*1.056))
