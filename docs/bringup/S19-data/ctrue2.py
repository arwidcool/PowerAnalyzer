import numpy as np
A=np.load("D:/pio-build/tmp/ctrue.npy"); r,V,I,s0,s1,p=A.T
# zero of each range at OUT+: MID from the resting code of midlevel2.py, HIGH from its own rest in this data
vb=np.arange(15)+.5; mz=np.array([1290,1274,1269,1276,1360,1404,1413,1398,1388,1354,1343,1377,1354,1336,1308.])
I=I.copy(); m=r==1
# corr was added in ctrue: keep it only for LOW; MID back to raw minus rest level (corr part of creep is under 1 uA here)
print("fit in MID/HIGH: I = a + C s, robust, with (new) and without (old) the pauses")
def fit(s,i):
    w=np.ones(len(s)); 
    for _ in range(12):
        X=np.c_[np.ones(len(s)),s]*w[:,None]; q=np.linalg.lstsq(X,i*w,rcond=None)[0]; e=i-q[0]-q[1]*s; k=1.5*np.median(abs(e))+1e-9; w=np.minimum(1,k/np.maximum(abs(e),1e-9))**.5
    return q,np.median(abs(e))
for nm,q in(("MID rise ramp",m&(p>=6)&(s0>8)),("MID fall ramp",m&(p>=6)&(s0<-3)),("MID fall tail",m&(p==0)&(s0<-1)),("MID all falls",m&(s0<-1)),("MID all",m),("HIGH fall ramp",(r==2)&(p>=6)&(s0<-20)),("HIGH fall tail",(r==2)&(p==0)&(s0<-5))):
    for a,b in((.5,3),(3,6),(6,9),(9,12),(12,15.2)):
        z=q&(V>=a)&(V<b)
        if z.sum()<25: continue
        (a0,c0),e0=fit(s0[z],I[z]); (a1,c1),e1=fit(s1[z],I[z]); print("%-15s %4.1f-%-4.1f n %4d old C %6.2f zero %7.1f left %6.1f | new C %6.2f zero %7.1f left %6.1f uA"%(nm,a,b,z.sum(),c0,a0,e0,c1,a1,e1))
