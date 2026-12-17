# real power-ups: the reading from the first answer on, nA, K1 open. Then the auto-zero result and two more.
import subprocess,sys,time,socket
NW=0x08000000; L=r"C:\Users\CIA\Documents\Lab Interface"
def q(*c): return subprocess.run([sys.executable,"-X","utf8","D:/pio-build/tmp/q.py","0",*c],capture_output=True,creationflags=NW,timeout=30).stdout.decode("utf-8","replace")
def k(v): subprocess.run([L+r"\.venv\Scripts\python.exe","tools/labctl.py","set","korad_ka3005ps","output",v,"--confirmed"],cwd=L,stdin=subprocess.DEVNULL,capture_output=True,creationflags=NW,timeout=25)
def az(): return " ".join(x.strip() for x in q("cal show").splitlines() if "auto-zero" in x)
for i in range(int(sys.argv[1])):
    k("false"); time.sleep(int(sys.argv[2]) if len(sys.argv)>2 else 5); k("true"); t0=time.time(); s=None
    while s is None and time.time()-t0<15:
        try: s=socket.create_connection(("192.168.0.104",5025),.5)
        except OSError: time.sleep(.1)
    s.settimeout(3); f=s.makefile("rb"); o=[]
    while time.time()-t0<16:
        a=[]
        for _ in range(60): s.sendall(b"MEAS?\n"); a.append(float(f.readline().split(b",")[1])*1e9)
        o.append("%.0fs %.1f"%(time.time()-t0,sum(a)/60)); time.sleep(1)
    s.close(); print("power",i+1," ".join(o),"|",az(),flush=True)
for i in range(2): q("cal zero"); time.sleep(9); print("again",az(),flush=True)
