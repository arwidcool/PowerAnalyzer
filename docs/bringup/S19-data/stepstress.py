# voltage steps at random times against the 10 s self-test: stepstress.py SECONDS
import serial,random,sys,time
p=serial.Serial("COM17",921600,timeout=.01)
def con(c,w=.3): p.reset_input_buffer(); p.write((c+"\r").encode()); time.sleep(w); return p.read(6000).decode("utf-8","replace")
for c,w in(("clear",.3),("vout 0",.3),("iset ma 100",.3),("en lmr 1",.8),("en cos 1",1.3),("k1 1",.4)): con(c,w)
open("D:/pio-build/tmp/now.txt","w").write("Fast voltage steps"); t0=time.time(); n=0; last=0; bad=0
while time.time()-t0<float(sys.argv[1]) and not bad:
    p.write(f"vout {random.choice((3,5,8,12,15))}\r".encode()); n+=1; time.sleep(random.uniform(.03,.12))
    if p.in_waiting>3000 or time.time()-last>5:
        r=p.read(9000).decode("utf-8","replace"); last=time.time(); f=con("faults",.15); bad="none" not in f; print(f"{time.time()-t0:4.0f}s steps {n}", "FAULT "+f if bad else "ok",flush=True)
        if "FAIL" in r: print(r[-300:])
v=con("show" if 0 else "acq"); print(v[v.find("pauses"):])
for c in("vout 0","k1 0","en cos 0","en lmr 0"): con(c)
open("D:/pio-build/tmp/now.txt","w").write("Done, output off")
