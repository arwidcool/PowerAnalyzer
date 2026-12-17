# LOW zero fine table: long mean of the shown current (MEAS?, every sample) at zero-load points, nothing on the posts, relay open.
# zfine.py up|down <from V> <to V> <out file> [settle s] [mean s]. One line per point as it is measured. Applies nothing.
import socket,time,serial,sys,re
d,lo,hi,out=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]),sys.argv[4]
SET=float(sys.argv[5]) if len(sys.argv)>5 else 8; AVG=float(sys.argv[6]) if len(sys.argv)>6 else 14
SKIP=(3.281,3.299)   # the INA jump band: no fine points there
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
c=lambda x:s.sendall((x+"\n").encode())
def q(x): c(x); return f.readline().decode().strip()
sp=serial.Serial("COM17",921600,timeout=.2)
def con(x,w=.6): sp.reset_input_buffer(); sp.write((x+"\r").encode()); time.sleep(w); return sp.read(20000).decode("utf-8","replace")
o=open(out,"w")
try:
    r=con("cal show zl",1.5)
    pts=[(int(a),float(b)) for a,b in re.findall(r"\n +(\d+) +(\d+\.\d+) +-?\d+ +-?\d+ +-?\d+ +-?\d+",r)]
    pts=[(k,v) for k,v in pts if lo<=v<=hi and v>0 and not SKIP[0]<v<SKIP[1]]
    if d=="down": pts=pts[::-1]
    print(len(pts),"points",[v for _,v in pts],flush=True)
    c("CURR 0.1"); c("VOLT 0"); c("SENS:APER 0.1"); c("OUTP ON"); time.sleep(1.5); c("OUTP OFF"); time.sleep(1)
    for x,w in (("k1 0",.3),("en lmr 1",.8),("en cos 1",1.5)): con(x,w)
    con(f"vout {pts[0][1]}",.3); time.sleep(15)   # the first step is a big one
    for k,v in pts:
        con(f"vout {v}",.2); time.sleep(SET); B=[]; te=time.time()+AVG
        while time.time()<te: B.append(float(q("MEAS?").split(",")[1])*1e9)
        m=sum(B)/len(B); sd=(sum((x-m)**2 for x in B)/(len(B)-1))**.5
        line=f"{k:3d} {v:7.3f} {m:+9.2f} {sd/len(B)**.5:6.2f} {len(B)}"; o.write(line+"\n"); o.flush(); print(line,flush=True)
finally:
    for x in ("vout 0","en cos 0","en lmr 0","k1 0"): con(x,.4)
    print("fault",q("SYST:FAUL?"),flush=True)
