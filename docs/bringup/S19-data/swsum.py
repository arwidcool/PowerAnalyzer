# swsum.py: table of the grouped sweep (zpic-17..24 logs): per voltage, relay open and closed, mean of the last 5 s,
# sd of the 0.1 s readings, standard error of that mean (sd / sqrt(n), lag-1 correlation shown), up and down sweeps.
import sys,statistics as S,collections
D="G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/docs/bringup/S19-data/"
def load(n):
    ph=collections.OrderedDict()
    for l in open(D+f"zpic-{n}.log"):
        p=l.split(); ph.setdefault(p[1],[]).append((float(p[2]),float(p[4])))
    return ph
def st(r):
    T=r[-1][0]; x=[i for t,i in r if t>=T-5]; m=S.mean(x); sd=S.pstdev(x)
    r1=sum((a-m)*(b-m) for a,b in zip(x,x[1:]))/max(sum((a-m)**2 for a in x),1e-9)
    return m,sd,sd/len(x)**.5,r1
out=[]; P=lambda s:(print(s,flush=True),out.append(s))
P("# zsweep-1: nothing on the posts, LOW range, per voltage relay open 25 s (live zero learning, hidden reading shown with 'cal dead 1') then closed 10 s; first point of each group longer")
P("# mean of the last 5 s of each phase (about 49 readings of 0.1 s); se = sd / sqrt(n); r1 = lag-1 correlation of the readings")
P("# dir   V    open_nA  closed_nA   sd_closed  se_closed   r1   file")
worst=0; nfail=0; nfailo=0; rows=0
for n,d in [(17,"up"),(18,"up"),(19,"up"),(20,"up"),(21,"down"),(22,"down"),(23,"down"),(24,"down")]:
    ph=load(n); vs=[k[4:] for k in ph if k.startswith("open")]
    for v in vs:
        if "closed"+v not in ph: continue
        a=st(ph["open"+v]); b=st(ph["closed"+v]); rows+=1
        nfail+=abs(b[0])>5; nfailo+=abs(a[0])>5; worst=max(worst,abs(a[0]),abs(b[0]))
        P(f"{d:5} {float(v):5.2f}  {a[0]:+7.1f}   {b[0]:+7.1f}    {b[1]:6.1f}    {b[2]:5.1f}   {b[3]:+5.2f}  zpic-{n}")
P(f"# {rows} points: outside 5 nA open {nfailo}, closed {nfail}; worst {worst:.1f} nA")
open(D+"zsweep-1.txt","w",newline="\n").write("\n".join(out)+"\n")
