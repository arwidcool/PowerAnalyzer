# zfapply.py <up file> <down file> [go]: correction per point = -(up + down)/2, written with 'cal zf k nA' (adds), then saved.
# Band points (3.283-3.295 V) copy their side's neighbour: low side from 3.28 V, high side from 3.30 V.
import sys,serial,time
def rd(p): return {int(l.split()[0]):(float(l.split()[1]),float(l.split()[2])) for l in open(p) if l.strip()}
u,d=rd(sys.argv[1]),rd(sys.argv[2]); go=len(sys.argv)>3 and sys.argv[3]=="go"
corr={}
for k in sorted(set(u)|set(d)):
    if k in u and k in d: corr[k]=-(u[k][1]+d[k][1])/2; note=f"up {u[k][1]:+8.1f} down {d[k][1]:+8.1f}"
    else: continue
    print(f"{k:3d} {u[k][0]:7.3f} V {note} -> add {round(corr[k]):+5d} nA",flush=True)
if 15 in corr: corr.update({16:corr[15],17:corr[15],18:corr[15]})
if 20 in corr: corr[19]=corr[20]
miss=sorted(set(u)^set(d)); print("in one pass only:",miss)
if go:
    sp=serial.Serial("COM17",921600,timeout=.2)
    for k,v in sorted(corr.items()):
        sp.reset_input_buffer(); sp.write(f"cal zf {k} {round(v)}\r".encode()); time.sleep(.25); r=sp.read(400).decode("utf-8","replace")
        if "zf [" not in r: print("FAILED",k,r); raise SystemExit(1)
    sp.reset_input_buffer(); sp.write(b"cal save\r"); t=time.time(); out=""
    while time.time()-t<8: out+=sp.read(2000).decode("utf-8","replace")
    print(" ".join(out.split()))
