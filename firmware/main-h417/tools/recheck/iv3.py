from cclib import *
con("clear"); con("range high"); w("CURR 2"); kp("load_on","false"); kp("mode","CC")
def pt(ma,v):
    w("VOLT %g"%v); time.sleep(1); M=[]
    for _ in range(15): M.append(float(q("MEAS?").split(",")[1])*1e3); time.sleep(.012)
    c,k,vv=raw(.25); z=(k==2)&(vv==0); r=((c[z]*2.5/65536-.05008)/20/.02*1e3).mean(); M=np.array(M)
    print("%5d mA %4g V: MEAS mean %8.2f sd %5.2f  raw %8.2f  diff %6.2f"%(ma,v,M.mean(),M.std(),r,M.mean()-r),flush=True)
try:
  w("VOLT 5"); w("OUTP ON"); time.sleep(1)
  for v in (2,5,9,12,14): pt(0,v)
  kp("cc_set",.1); kp("load_on","true")
  for v in (2,9,14): pt(100,v)
  kp("cc_set",1)
  for v in (5,14): pt(1000,v)
finally: w("OUTP OFF"); kp("load_on","false"); con("range auto"); w("CURR 0.1"); w("VOLT 5"); print(q("SYST:FAUL?"))
