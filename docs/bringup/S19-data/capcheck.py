# what a capsoak.py run shows after each step, the resting value taken off: capcheck.py FILE.csv
import sys,numpy as np
ev=[];D=[]
for l in open(sys.argv[1]):
    if l[0]=="#": a=l.split(); ev.append((float(a[1]),float(a[2])))
    elif l.count(",")==3: D.append([float(x) for x in l.split(",")])
D=np.array(D);t,y=D[:,0],D[:,3];v=0
for j,(te,vn) in enumerate(ev):
    end=ev[j+1][0] if j+1<len(ev) else t[-1]; o=y[(t>te+6)&(t<end-.05)]; s=[]
    if len(o)<9: continue
    for a,b in((0,.1),(.1,.2),(.2,.4),(.5,1),(1,2),(3,5)):
        q=y[(t>te+a)&(t<te+b)]; s.append(f"{a:g}s {q[np.argmax(abs(q))]-o.mean():+.0f} max" if a==0 and len(q) else "-" if not len(q) else f"{a:g}s {q.mean()-o.mean():+.2f}")
    print(f"{v:g}->{vn:g} V  rest {o.mean():+.2f} rms {o.std():.2f} step-to-step {np.diff(o).std()/2**.5:.2f} | "+"  ".join(s)); v=vn
