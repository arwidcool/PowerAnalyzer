# rawcap2.py <out.bin> <steps file>: rawcap.py without the USB console (gone 12-18): every stream byte (port 5026) to a file,
# SCPI steps logged against the byte count. steps: "<seconds after start> scpi <text>". OUTP ON closes K1.
# Writes <out.bin>.ev "t_s bytes kind text" (a VOLT step is written as "con vout <V>" so rawdec/secres read it as before).
# Stops at a fault (checked every 5 s) and always ends with OUTP OFF, VOLT 0.
import socket,time,sys,threading
out,stepf=sys.argv[1],sys.argv[2]
steps=[(float(l.split(None,2)[0]),l.split(None,2)[1],l.split(None,2)[2].strip()) for l in open(stepf) if l.strip() and not l.startswith("#")]
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
f0=q("SYST:FAUL?")
if not f0.startswith("0"): print("FAULT BEFORE TEST, stopped: "+f0,flush=True); sys.exit(1)
st=socket.create_connection(("192.168.0.104",5026),5); st.settimeout(2)
fo=open(out,"wb"); ev=open(out+".ev","w"); nb=[0]; stop=[False]
def rx():
    while not stop[0]:
        try: d=st.recv(1<<16)
        except socket.timeout: continue
        if not d: break
        fo.write(d); nb[0]+=len(d)
th=threading.Thread(target=rx,daemon=True)
sc.sendall(b"ACQ ON\n"); time.sleep(.3); th.start(); time.sleep(1.0)
if nb[0]==0:
    stop[0]=True; print("NO STREAM DATA in 1 s: stopped before any step",flush=True); sys.exit(1)
t0=time.time(); chk=5.0; bad=""
try:
    for t,kind,txt in steps:
        while time.time()-t0<t:
            time.sleep(.005)
            if time.time()-t0>=chk:
                chk+=5.0; f=q("SYST:FAUL?")
                if not f.startswith("0"): bad=f; break
        if bad: print(f"FAULT at {time.time()-t0:.1f} s, stopped, data after here invalid: {bad}",flush=True); break
        b=nb[0]; sc.sendall((txt+"\n").encode())
        w=txt.split()
        ev.write(f"{time.time()-t0:.4f} {b} "+(f"con vout {w[1]}" if w[0]=="VOLT" else f"scpi {txt}")+"\n"); ev.flush()
        print(f"{time.time()-t0:7.3f} s {b/1e6:8.2f} MB  {txt}",flush=True)
finally:
    for x in ("OUTP OFF","VOLT 0"): sc.sendall((x+"\n").encode()); time.sleep(.3)
    time.sleep(.5); stop[0]=True; th.join(3); fo.close()
    print("bytes",nb[0],"fault",q("SYST:FAUL?"),"OUTP?",q("OUTP?"),flush=True)
