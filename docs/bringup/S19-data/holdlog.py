# holdlog.py OUT.txt [keep] V:SECS ..  : hold each voltage; every stream sample averaged here to 1 s means, chip and panel temperature beside
# them. Long holds without gigabytes of raw file (HW-26 26.326: does the zero level follow the temperature?). "off:SECS" = output off.
# Lines: clock  s  set V  OUT+ V  LOW raw nA (gain and offset of the board, no zero table, no model)  LOW samples  chip C  panel C  rms of the raw samples in that second: LOW nA, OUT+ mV
# Ends with the output off, unless keep: then the last voltage stays for the next record.
import os,re,socket,struct,sys,threading,time
import numpy as np, serial
out=sys.argv[1]; a=sys.argv[2:]; keep=a[0]=="keep"; H=[x.split(":") for x in a[keep:]]
if os.path.exists(out): sys.exit("STOPPED: "+out+" exists")
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
def cmd(x): sc.sendall((x+"\n").encode()); time.sleep(.05)
f0=q("SYST:FAUL?")
if not f0.startswith("0"): sys.exit("FAULT BEFORE TEST, stopped: "+f0)
T=["-","-"]; stop=[False]; now=["off"]; t0=time.time(); L=2.5/65536; o=open(out,"w",buffering=1); bad=""
def parse(h,f):   # the frame layout of rawdec/src/main.rs
    mg,=struct.unpack_from("<I",h); fb,=struct.unpack_from("<I",h,8); cnt,=struct.unpack_from("<H",h,24); co,fo=struct.unpack_from("<II",h,52)
    assert mg==0x31534150,"lost the frame start"
    d=h+f.read(fb-64); return np.frombuffer(d,"<u2",cnt,co),np.frombuffer(d,"u1",cnt,fo)
def con():
    sp=serial.Serial("COM17",921600,timeout=.2); lt=0
    while not stop[0]:
        if time.time()-lt>2: sp.write(b"rails\r"); lt=time.time()
        l=sp.readline().decode("utf-8","replace")
        for i,n in enumerate(("chip","panel")):
            m=re.search(n+r" (-?[\d.]+) C",l)
            if m: T[i]=m[1]
    sp.close()
def rx():
    st=socket.create_connection(("192.168.0.104",5026),5); st.settimeout(2); f=st.makefile("rb",1<<20); n=s=nv=v=0; q2=[0.,0.]; t=int(time.time())
    while not stop[0]:
        h=f.read(64)
        if len(h)<64: break
        c,g=parse(h,f); ok=(g&0x30)==0
        i=c[ok&((g&7)==0)]; n+=len(i); s+=int(i.sum(dtype=np.int64)); q2[0]+=float((i.astype(float)**2).sum()); i=c[ok&((g&7)==3)]; nv+=len(i); v+=int(i.sum(dtype=np.int64)); q2[1]+=float((i.astype(float)**2).sum())
        if int(time.time())!=t:
            t=int(time.time())
            na=((s/n*L-.05)/4000*1e9)*1.024357+128 if n else float("nan")
            o.write("%s %7.1f %5s %9.5f %10.1f %6d %s %s %7.1f %6.3f\n"%(time.strftime("%H:%M:%S"),time.time()-t0,now[0],v/max(nv,1)*L/.153976,na,n,*T,max(q2[0]/max(n,1)-(s/max(n,1))**2,0)**.5*L/4000*1e9,max(q2[1]/max(nv,1)-(v/max(nv,1))**2,0)**.5*L/.153976*1e3)); n=s=nv=v=0; q2=[0.,0.]
cmd("ACQ ON"); time.sleep(.3); th=[threading.Thread(target=x,daemon=True) for x in (con,rx)]; [x.start() for x in th]
try:
    cmd("CURR 0.1"); on=False
    for V,secs in H:
        if V=="off": cmd("OUTP OFF"); on=False
        else:
            cmd("VOLT "+V)
            if not on: cmd("OUTP ON"); on=True
        now[0]=V; e=time.time()+float(secs); print(time.strftime("%H:%M:%S"),V,secs,flush=True)
        while time.time()<e:
            time.sleep(min(5,max(.01,e-time.time()))); x=q("SYST:FAUL?")
            if not x.startswith("0"): bad=x; break
            if not th[1].is_alive(): bad="stream ended"; break
        if bad: break
finally:
    stop[0]=True
    if bad or not keep or H[-1][0]=="off": cmd("OUTP OFF"); cmd("VOLT 0")
    print("end",time.strftime("%H:%M:%S"),bad or "no fault","OUTP",q("OUTP?"),flush=True)
