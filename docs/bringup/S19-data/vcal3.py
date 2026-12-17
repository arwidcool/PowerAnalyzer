# Keithley on the posts (DCV, no load) against the slow ADC (sense) and the fast ADC (MEAS:VOLT?). vcal3.py [volts ...]
import re,serial,socket,subprocess,sys,time
L="C:/Users/CIA/Documents/Lab Interface"
def lab(*a):
    r=subprocess.run([L+"/.venv/Scripts/python.exe","tools/labctl.py",*a],cwd=L,capture_output=True,text=True,stdin=subprocess.DEVNULL,timeout=20,creationflags=subprocess.CREATE_NO_WINDOW)
    return (r.stdout+r.stderr).strip()
p=serial.Serial("COM17",921600,timeout=.05)
def con(x): p.reset_input_buffer(); p.write((x+"\r").encode()); time.sleep(.25); return p.read(3000).decode("utf-8","replace")
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
def q(c): s.sendall((c+"\n").encode()); return f.readline().decode().strip()
def note(t): open("D:/pio-build/tmp/now.txt","w").write(t)
V=[float(x) for x in sys.argv[1:]] or [.5,1,2,3,4,5,6,7,8,9,10,11,12,12.5,12.8,13.1,13.4,13.7,14,14.3,14.6,14.9,15.2,5]
t0=time.time(); last=0; worst=[0,0,0]
try:
    s.sendall(b"CURR 0.1;:SENS:APER 0.1\n")
    for v in V:
        note(f"{v} V, Keithley against the board"); s.sendall(f"VOLT {v};OUTP ON\n".encode()); time.sleep(2.4+.2*abs(v-last)); last=v
        a=[float(q("MEAS:VOLT?")) for _ in range(3)]; k1=float(lab("get","keithley_2000","fetch")); k2=float(lab("get","keithley_2000","fetch"))
        a+=[float(q("MEAS:VOLT?")) for _ in range(3)]; m=re.search(r"reads (-?[\d.]+) V",con("sense")); sl=float(m[1]); fa=sum(a)/6; k=(k1+k2)/2
        if v>=.5 and abs(k-v)>.2: print("wiring? Keithley",k); break
        e=((k-v)*1e3,(sl-k)*1e3,(fa-k)*1e3); worst=[max(w,abs(x)) for w,x in zip(worst,e)]
        print(f"{time.time()-t0:4.0f}s set {v:5.2f}  Keithley {k:9.5f}  out-set {e[0]:+.2f}  slow-K {e[1]:+.2f}  fast-K {e[2]:+.2f} mV",flush=True)
    print("worst mV: out-set %.2f  slow-K %.2f  fast-K %.2f"%tuple(worst),q("SYST:FAUL?"))
finally:
    s.sendall(b"OUTP OFF;VOLT 0;:SENS:APER 0.01\n"); time.sleep(2); print("OUTP",q("OUTP?")); note("Done, output off")
