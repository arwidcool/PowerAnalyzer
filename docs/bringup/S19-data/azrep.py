# auto-zero: reference, repeats, then real power-ups. K1 open.
import subprocess,sys,time,socket
NW=0x08000000; L=r"C:\Users\CIA\Documents\Lab Interface"
def q(*c): return subprocess.run([sys.executable,"-X","utf8","D:/pio-build/tmp/q.py","0",*c],capture_output=True,creationflags=NW,timeout=30).stdout.decode("utf-8","replace")
def k(v): subprocess.run([L+r"\.venv\Scripts\python.exe","tools/labctl.py","set","korad_ka3005ps","output",v,"--confirmed"],cwd=L,stdin=subprocess.DEVNULL,capture_output=True,creationflags=NW,timeout=25)
def az(): return " ".join(x.strip() for x in q("cal show").splitlines() if "auto-zero" in x)
def idle():
    for _ in range(20):
        try: s=socket.create_connection(("192.168.0.104",5025),1); break
        except OSError: time.sleep(.5)
    f=s.makefile("rb"); a=[]
    for _ in range(60): s.sendall(b"MEAS?\n"); a.append(float(f.readline().split(b",")[1])*1e9)
    s.close(); return sum(a)/60
if "ref" in sys.argv:
    q("cal zero ref"); time.sleep(6); print("ref  ",az(),flush=True); q("cal save"); time.sleep(2)
for i in range(4): q("cal zero"); time.sleep(5); print("again",i+1,az(),flush=True)
for i in range(5):
    k("false"); time.sleep((4,4,15,4,4)[i]); k("true"); time.sleep(7); print("power",i+1,az()," | idle %.1f nA"%idle(),flush=True)
print(q("faults")[-200:],flush=True)
