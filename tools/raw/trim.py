# trim.py <cap.bin>: copy <cap.bin>.ms.csv to <cap.bin>.fit.csv up to the OUTP OFF event (lines by byte share). Light glue.
import sys,os
b=sys.argv[1]; L=open(b+".ms.csv").read().split("\n"); n=len(L)-2
ev=[l.split() for l in open(b+".ev")]; off=[int(e[1]) for e in ev if "OUTP OFF" in " ".join(e)][-1]
k=int(off/os.path.getsize(b)*n)-300
open(b+".fit.csv","w").write("\n".join(L[:k+1])+"\n"); print(b,n,"->",k)
