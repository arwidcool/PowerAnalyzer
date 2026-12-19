# zpicplot2.py zpic-N.log out.png "title": one panel per voltage, relay open then closed, 0.1 s readings and 1 s means
import sys,matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
d={}; TO=float(sys.argv[4])
for l in open(sys.argv[1]):
    p=l.split()
    if len(p)!=5: continue
    k=p[1]; st="open" if k.startswith("open") else "closed"; v=k[len(st):]
    d.setdefault(v,{}).setdefault(st,[]).append((float(p[2]),float(p[4])))
vs=sorted(d,key=float); fig,ax=plt.subplots(2,3,figsize=(15,8),sharey=True)
for a,v in zip(ax.flat,vs):
    o=d[v].get("open",[]); c=[(t+TO,x) for t,x in d[v].get("closed",[])]
    a.axhspan(-5,5,color="#bfe6bf",zorder=0); a.axhline(0,color="#888",lw=.6)
    for seg,col,lab,y in ((o,"#1f6fb4","relay open",230),(c,"#c0392b","relay closed",195)):
        if not seg: continue
        a.plot([t for t,_ in seg],[x for _,x in seg],color=col,lw=.6,alpha=.45)
        m=[]
        for s in range(int(seg[0][0]),int(seg[-1][0])+1):
            x=[yy for t,yy in seg if s<=t<s+1]
            if x: m.append((s+.5,sum(x)/len(x)))
        a.plot([t for t,_ in m],[x for _,x in m],color=col,lw=2.2,label=lab+" (1 s mean)")
        last=[yy for t,yy in seg if t>=seg[-1][0]-5]
        a.text(seg[-1][0]-9,y,f"last 5 s {sum(last)/len(last):+.0f} nA",color=col,fontsize=9)
    a.axvline(TO,color="#555",ls="--",lw=.8); a.set_title(f"{v} V"); a.set_ylim(-360,260); a.set_xlabel("s"); a.grid(alpha=.25)
ax[0][0].set_ylabel("nA"); ax[1][0].set_ylabel("nA"); ax[0][0].legend(loc="lower left",fontsize=8)
fig.suptitle(sys.argv[3],fontsize=11); fig.tight_layout(); fig.savefig(sys.argv[2],dpi=110)
