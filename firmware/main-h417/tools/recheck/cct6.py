from cclib import *
# CC mode, load in CV. argv: volts a,b  limits mA a,b  [console commands before, joined by ;]  [name]
# error = unit's own corrected reading less the limit; swing = sd of 0.1 ms means of every raw sample, % of limit
T=time.strftime("%H%M%S"); VV=[float(x) for x in sys.argv[1].split(",")]; L=[int(x) for x in sys.argv[2].split(",")]
pre=[x for x in (sys.argv[3] if len(sys.argv)>3 else "").split(";") if x]; name=sys.argv[4] if len(sys.argv)>4 else "CC"
con("clear"); con("range auto")
for x in pre: con(x)
bad=0; n=0; ws=0
try:
  for vv in VV:
    w("OUTP OFF"); kp("load_on","false"); kp("mode","CV"); kp("cv_set",vv); w(f"VOLT {min(vv+2,15)}"); w(f"CURR {L[0]/1000}"); time.sleep(.3); kp("load_on","true"); w("OUTP ON"); time.sleep(1.)
    for l in L:
        w(f"CURR {l/1000}"); time.sleep(.7); c,k,v=raw(.3,f"D:/pio-build/raw/raw-{name}-{vv}V-{l}-{T}.bin"); s=stat(c,k,v); m=q("MEAS?").split(","); f=q("SYST:FAUL?")
        z=(k<=2)&(v==0); r=k[z]; i=(c[z]*2.5/65536-.05008)/20/np.array([200.,2.,.02])[r]*1e3; b=i[:len(i)//80*80].reshape(-1,80).mean(1); sw=b.std(); e=float(m[1])*1e3-l
        lim=max(1.,.05*l); eo=abs(e)>1+.005*l; n+=1; bad+=eo; ws=max(ws,sw/l*100 if sw>1 else 0)
        cc=re.search(r"CC: .*",con("iset")); cc=cc[0].strip() if cc else ""
        print(f"{vv:4} V {l:4} mA: unit {float(m[1])*1e3:8.2f} mA {float(m[0]):7.3f} V error {e:7.2f}{' OVER' if eo else ''} | swing {sw:6.2f} mA{' OVER' if sw>lim else ''} OUT+ {s['vmn']:.2f}..{s['vmx']:.2f} | {s['pct']} ch {s['ch']} | fault {f} | {cc}",flush=True)
        if not f.startswith("0"): con("clear"); break
finally:
  w("OUTP OFF"); kp("load_on","false"); w("CURR 0.1"); w("VOLT 5")
print(f"{n} points, {bad} over, worst swing {ws:.1f} %")
