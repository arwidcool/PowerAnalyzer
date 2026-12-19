# pspool.py: bench scripts talk to the unit through the live page server (pa_monitor.py --spool), so the page stays up.
#   scpi("VOLT 3") / con("cal terms"): one line each, sent within 0.1 s. readings(t0): [time, V, nA] since t0.
#   events(t0): [time, text] of every SCPI line sent. conlines(t0): [time, text] the unit printed.
import os,time
D="D:/pio-build/tmp/spool"; _n=[0]
def _put(ext,lines):
    _n[0]+=1; b=os.path.join(D,f"{time.time():.3f}-{os.getpid()}-{_n[0]:04d}")
    with open(b+".tmp","w",encoding="utf-8") as f: f.write("\n".join(lines)+"\n")
    os.replace(b+".tmp",b+ext)
def scpi(*lines): _put(".scpi",lines)
def con(*lines): _put(".con",lines)
def _tail(name,t0,nbytes=4000000):
    p=os.path.join(D,name); out=[]
    with open(p,"rb") as f:
        f.seek(0,2); n=f.tell(); f.seek(max(0,n-nbytes)); d=f.read().decode("utf-8","replace").split("\n")
    for x in d[1 if n>nbytes else 0:]:
        a=x.split(" ",1)
        try: t=float(a[0])
        except ValueError: continue
        if t>=t0 and len(a)>1: out.append((t,a[1]))
    return out
def readings(t0):
    r=[]
    for t,x in _tail("readings.log",t0):
        if not x.startswith("E "):
            v,a=x.split(); r.append((t,float(v),float(a)))
    return r
def events(t0): return [(t,x[2:]) for t,x in _tail("readings.log",t0) if x.startswith("E ")]
def conlines(t0): return _tail("console.log",t0)
def ask(cmd,wait=1.2):
    t0=time.time(); con(cmd); time.sleep(wait); return [x for t,x in conlines(t0) if not x.startswith("> ")]
