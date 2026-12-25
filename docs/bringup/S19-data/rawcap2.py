# rawcap2.py <out.bin> <steps file>: rawcap.py without the USB console (gone 12-18): every stream byte (port 5026) to a file,
# SCPI steps logged against the byte count. steps: "<seconds after start> scpi <text>" or "... con <console text>". OUTP ON closes K1.
# Writes <out.bin>.ev "t_s bytes kind text" (a VOLT step is written as "con vout <V>" so rawdec/secres read it as before).
# Stops at a fault (checked every 5 s) and always ends with OUTP OFF, VOLT 0.
import os,socket,time,sys,threading,queue,ctypes
out,stepf=sys.argv[1],sys.argv[2]
if os.path.exists(out): print("STOPPED: "+out+" exists already. A record is never overwritten: use a new name.",flush=True); sys.exit(1)
steps=[(float(l.split(None,2)[0]),l.split(None,2)[1],l.split(None,2)[2].strip()) for l in open(stepf) if l.strip() and not l.startswith("#")]
sc=socket.create_connection(("192.168.0.104",5025),3); sc.settimeout(4); fs=sc.makefile("rb")
def q(x): sc.sendall((x+"\n").encode()); return fs.readline().decode().strip()
f0=q("SYST:FAUL?")
if not f0.startswith("0"): print("FAULT BEFORE TEST, stopped: "+f0,flush=True); sys.exit(1)
if os.name=="nt": ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1),0x80)   # high: under PC load the reader stalled up to 0.4 s and 1.4 M samples were lost (26.448)
st=socket.socket(); st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,8<<20); st.settimeout(5); st.connect(("192.168.0.104",5026)); st.settimeout(2)
WQ=queue.Queue()   # the disk has its own thread: a slow write does not stop the reading
def wt():
    while (d:=WQ.get()) is not None: fo.write(d)
fo=open(out,"wb"); ev=open(out+".ev","w"); qf=open(out+".q.txt","w"); nb=[0]; stop=[False]; CQ=[]   # CQ: "con <text>" steps, typed on the console by the thread that has it
def con():   # the board's own console lines beside the record: a protection's reason and readings are printed only there
    import serial
    try: sp=serial.Serial("COM17",921600,timeout=.2)
    except Exception as e: print("console not recorded:",e,flush=True); return
    with open(out+".con.txt","w",buffering=1) as fc:
        sp.write(b"cal show zl\rcal show\r"); last=lt=time.time()   # the auto-zero in use: the score takes off what the board takes off
        while not stop[0] or CQ:
            while CQ: sp.write((CQ.pop(0)+"\r").encode()); time.sleep(.05)
            if time.time()-last>30: sp.write(b"cal show zl\rcal show\r"); last=time.time()
            if time.time()-lt>5: sp.write(b"rails\r"); lt=time.time()   # chip and panel temperature: does the zero follow them?
            l=sp.readline().decode("utf-8","replace").strip()
            if l: fc.write(f"{time.time():.3f} {l}\n")
    sp.close()
def rx():
    while not stop[0]:
        try: d=st.recv(1<<16)
        except socket.timeout: continue
        if not d: break
        WQ.put(d); nb[0]+=len(d)
wth=threading.Thread(target=wt,daemon=True); wth.start(); th=threading.Thread(target=rx,daemon=True)
th.start(); sc.sendall(b"ACQ ON\n"); time.sleep(1.3)   # read from the first byte: 0.3 s later the PC's buffer was full and every record lost 0.25 s (26.366)
if nb[0]==0:
    stop[0]=True; print("NO STREAM DATA in 1 s: stopped before any step",flush=True); sys.exit(1)
threading.Thread(target=con,daemon=True).start()
t0=time.time(); chk=5.0; bad=""
try:
    for t,kind,txt in steps:
        while time.time()-t0<t:
            time.sleep(.005)
            if time.time()-t0>=chk:
                chk+=5.0; f=q("SYST:FAUL?")
                if not f.startswith("0"): bad=f; break
        if bad: print(f"FAULT at {time.time()-t0:.1f} s, stopped, data after here invalid: {bad}",flush=True); break
        b=nb[0]
        if txt.endswith("?"):   # a question: the board's own answer beside the raw samples of the same moment
            t1=time.time()-t0; r=q(txt); qf.write(f"{t1:.4f} {b} {time.time()-t0:.4f} {nb[0]} {txt} {r}\n"); qf.flush(); continue
        if kind=="con": CQ.append(txt)
        else: sc.sendall((txt+"\n").encode())
        w=txt.split()
        ev.write(f"{time.time()-t0:.4f} {b} "+(f"con vout {w[1]}" if w[0]=="VOLT" else f"scpi {txt}")+"\n"); ev.flush()
        print(f"{time.time()-t0:7.3f} s {b/1e6:8.2f} MB  {txt}",flush=True)
finally:
    for x in ("OUTP OFF","VOLT 0"): sc.sendall((x+"\n").encode()); time.sleep(.3)
    time.sleep(.5); stop[0]=True; th.join(3); WQ.put(None); wth.join(30); fo.close()
    print("bytes",nb[0],"fault",q("SYST:FAUL?"),"OUTP?",q("OUTP?"),flush=True)
