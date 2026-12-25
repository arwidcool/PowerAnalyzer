# z33.py backup.txt [write] : corrected LOW zero points round 3.3 V, from the sweep zs1222 (HW-26 26.319). Old table saved first. Without 'write': dry run.
import serial,time,re,sys,os
W={3250:16486,3280:16844,3295:16885,3300:62435,3320:62497,3350:62609,3400:62806}
sp=serial.Serial("COM17",921600,timeout=.05); sp.reset_input_buffer()
def cmd(c,t=.25,q=.12):
    sp.write((c+"\r").encode()); o=b""; e=time.time()+t; l=time.time()
    while time.time()<e+3:
        b=sp.read(4096)
        if b: o+=b; l=time.time()
        elif time.time()>e and time.time()-l>q: break
    return o.decode("utf-8","replace")
def table():
    r=cmd("cal show zl",1.2,.3); return [(int(a)*1000+int(b),int(lo)+int(f)) for a,b,lo,f in re.findall(r"\n +\d+ +(\d+)\.(\d+) +(-?\d+) +-?\d+ +-?\d+ +(-?\d+)",r)],r
cmd(""); T,txt=table(); za=cmd("cal za",1); print("points",len(T)); assert len(T)>40
if os.path.exists(sys.argv[1]): sys.exit("backup exists")
open(sys.argv[1],"w").write(txt+"\n"+za)
D=dict(T); print({v:(D.get(v),w) for v,w in W.items()})
if len(sys.argv)<3: sys.exit()
T,_=table(); ax=[v for v,_ in T]
for v,w in W.items():
    k=ax.index(v); d=w-T[k][1]
    if d: print(v,cmd("cal zf %d %d"%(k,d),.1,.06).strip()[-60:])
print(cmd("cal za %d -84 -96"%ax.index(3280)).strip()[-70:])
N,_=table(); print("left",{v:n-W[v] for v,n in N if v in W}); print("others changed",[(v,n-D[v]) for v,n in N if v in D and v not in W and n!=D[v]])
z2=cmd("cal za",1); print("curve terms before/after",za.count("sag"),z2.count("sag"))
open("zl-26322.txt","w").write("\n".join("%d %d"%x for x in N)+"\n")
