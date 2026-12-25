# around each loss: arrival, send time of the unit, sequence, lost_gap, first, OUT+
import numpy as np
b=np.memmap("D:/pio-build/raw/raw-FS6-1223.bin",np.uint8,"r"); k=len(b)//6232; h=np.array(b[:k*6232].reshape(k,6232)[:,:88]).view("<u4"); g=np.flatnonzero(h[:,7]>0); t=h[:,11].astype(np.int64)
print("frames",k,"with loss",len(g))
for i in g[:14]:
    print("frame %6d lost %7d slots = %6.1f ms | unit time step %7.1f ms | first step %8d | seq step %d | drops step %d"%(i,h[i,7],h[i,7]/800,(t[i]-t[i-1])/1e3,int(h[i,5])-int(h[i-1,5]),int(h[i,3])-int(h[i-1,3]),int(h[i,9])-int(h[i-1,9])))
