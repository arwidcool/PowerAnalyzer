# zpicplot.py zpic-1.txt out.png: one panel per voltage, relay open then closed, 0.1 s readings and 1 s means
import sys,matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
d={}
for l in open(sys.argv[1]):
    p=l.split()
    if len(p)!=3 or not p[0].startswith(("open","closed")): continue
    k=p[0]; st="open" if k.startswith("open") else "closed"; v=k[len(st):]
    d.setdefault(v,{}).setdefault(st,[]).append((float(p[1]),float(p[2])))
vs=sorted(d,key=float); fig,ax=plt.subplots(2,3,figsize=(15,8),sharey=True)
for a,v in zip(ax.flat,vs):
    o=d[v].get("open",[]); c=[(t+22,x) for t,x in d[v].get("closed",[])]
    a.axhspan(-10,10,color="#d8efd8",zorder=0); a.axhline(0,color="#888",lw=.6)
    for seg,col,lab in ((o,"#1f6fb4","relay open"),(c,"#c0392b","relay closed")):
        if not seg: continue
        a.plot([t for t,_ in seg],[x for _,x in seg],color=col,lw=.6,alpha=.45)
        m=[]; 
        for s in range(int(seg[0][0]),int(seg[-1][0])+1):
            x=[y for t,y in seg if s<=t<s+1]
            if x: m.append((s+.5,sum(x)/len(x)))
        a.plot([t for t,_ in m],[x for _,x in m],color=col,lw=2.2,label=lab+" (1 s mean)")
        last=[y for t,y in seg if t>=seg[-1][0]-5]
        a.text(seg[-1][0]-6, 230 if col=="#1f6fb4" else 195, f"last 5 s {sum(last)/len(last):+.0f} nA",color=col,fontsize=9)
    a.axvline(22,color="#555",ls="--",lw=.8); a.set_title(f"{v} V"); a.set_ylim(-360,260); a.set_xlabel("s"); a.grid(alpha=.25)
ax[0][0].set_ylabel("nA"); ax[1][0].set_ylabel("nA"); ax[0][0].legend(loc="lower left",fontsize=8)
fig.suptitle("Shown current, nothing on the posts but the Keithley (10 MOhm, its 100 nA/V taken off). Green band: +-10 nA. Open: the hidden reading (page shows 0)",fontsize=11)
fig.tight_layout(); fig.savefig(sys.argv[2],dpi=110)
