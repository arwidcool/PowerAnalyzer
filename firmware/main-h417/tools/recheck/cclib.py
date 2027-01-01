import sys,socket,time,numpy as np,subprocess,serial,os,re
import os; IP=os.environ["PA_IP"]; _s=socket.create_connection((IP,5025),4); _s.settimeout(3)
def q(x):
    _s.sendall((x+"\n").encode()); return _s.recv(400).decode().strip()
def w(x): _s.sendall((x+"\n").encode())
_sp=serial.Serial(); _sp.port="COM17"; _sp.baudrate=921600; _sp.timeout=.2; _sp.dtr=False; _sp.rts=False; _sp.open()
def con(x,t=.35):
    _sp.reset_input_buffer(); _sp.write((x+"\r\n").encode()); time.sleep(t); return _sp.read(_sp.in_waiting).decode(errors="replace")
L=os.path.expanduser("~/Documents/Lab Interface")
def lab(*a):
    r=subprocess.run([L+"/.venv/Scripts/python.exe","tools/labctl.py",*a],cwd=L,capture_output=True,text=True,timeout=25,creationflags=subprocess.CREATE_NO_WINDOW,env=dict(os.environ,PYTHONIOENCODING="utf-8"))
    return (r.stdout+r.stderr).strip()[:160]
def kp(i,v):
    r=lab("set","kunkin_kp184",i,str(v),"--confirmed")
    if "Error" in r or "Traceback" in r or "refused" in r: raise SystemExit("load does not answer: "+r[-120:])   # no load = no result (12-24: a whole re-check without it)
    return r
def raw(sec,name=None):
    st=socket.socket(); st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,8<<20); st.settimeout(3); st.connect((IP,5026)); t=time.time(); B=[]
    while time.time()-t<sec: B.append(st.recv(1<<16))
    st.close(); d=b"".join(B)
    if name:
        assert not os.path.exists(name); open(name,"wb").write(d)
    return dec(np.frombuffer(d,np.uint8))
def dec(b):
    F=6232; m=len(b)//F; a=b[:m*F].reshape(m,F)
    c=a[:,88:4184].copy().view("<u2").reshape(-1).astype(float); f=a[:,4184:].reshape(-1); k=f&7; v=(f>>4)&3
    return c,k,v
R={0:200.,1:2.,2:.02}
def stat(c,k,v):
    o={}
    i=np.full(len(c),np.nan)
    for r in R:
        z=(k==r)&(v==0); i[z]=(c[z]*2.5/65536-.05008)/20/R[r]*1e3
    u=c[k==3]*2.5/65536/.153976
    ci=k<=2; ch=int((np.diff(k[ci].astype(int))!=0).sum()); n=ci.sum()
    x=i[ci]; x=x[~np.isnan(x)]
    return dict(ma=x.mean(),sd=x.std(),mn=x.min(),mx=x.max(),v=u.mean(),vmn=u.min(),vmx=u.max(),ch=ch,pct=[round(100*((k==r).sum()/n)) for r in R])
def trips():
    m=re.search(r"trips (\d+)",con("fold")); return int(m[1]) if m else -1
