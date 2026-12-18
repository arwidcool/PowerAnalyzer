# zfapply.py <corr file: "k d" lines> <log>: cal zf k d for each line (adds d nA to fine point k), replies logged. Not saved.
import sys; sys.path.insert(0,"D:/pio-build/tmp/z"); from nlib import Con
c=Con(); o=open(sys.argv[2],"a")
for l in open(sys.argv[1]):
    p=l.split()
    if len(p)<2 or l.startswith("#"): o.write(l); continue
    r=c(f"cal zf {p[0]} {p[1]}",.6); s=f"k {p[0]} {p[1]} | {r}"; print(s,flush=True); o.write(s+"\n")
