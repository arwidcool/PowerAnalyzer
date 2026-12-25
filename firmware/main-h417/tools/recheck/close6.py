# CC switched on with the set voltage close over the load's. swing = sd of 0.1 ms means
from cclib import *
def go(vv,l,up):
    w("OUTP OFF"); kp("load_on","false"); kp("cv_set",vv); w(f"VOLT {vv+up:.3f}"); w(f"CURR {l}"); kp("load_on","true"); w("OUTP ON"); t0=time.time()
    while q("OUTP:STAT?")[0]!="1" and time.time()-t0<8: time.sleep(.1)
    time.sleep(.6); c,k,f=raw(.15); z=(k<=2)&(f==0); i=(c[z]*2.5/65536-.05008)/20/np.array([200.,2.,.02])[k[z]]*1e3; b=i[:len(i)//80*80].reshape(-1,80).mean(1); return b.std(),b.mean()
bad=n=0
try:
    kp("mode","CV")
    for up in (.1,.2,.3):
        o=[]
        for vv,l in ((3.,.3),(3.,1.),(9.,.3),(5.,.1)):
            s,m=go(vv,l,up); n+=1; bad+=s>max(1,.05*l*1e3) or abs(m-l*1e3)>5+.01*l*1e3; o.append("%gV %gmA: %.1f (mean %.0f)"%(vv,l*1e3,s,m))
        print("+%.2f V |"%up," | ".join(o),q("SYST:FAUL?"),flush=True)
finally: w("OUTP OFF"); kp("load_on","false"); kp("mode","CC"); w("CURR 0.1"); w("VOLT 5"); print(bad,"swing of",n)
