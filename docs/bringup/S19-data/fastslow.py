# fast ADC (MEAS:VOLT?, the page) against the slow ADC (sense, sets the output). Nothing connected.
import serial,socket,time,re
p=serial.Serial("COM17",921600,timeout=.05)
def con(x): p.reset_input_buffer(); p.write((x+"\r").encode()); time.sleep(.25); return p.read(3000).decode("utf-8","replace")
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
def q(c): s.sendall((c+"\n").encode()); return f.readline().decode().strip()
def note(t): open("D:/pio-build/tmp/now.txt","w").write(t)
try:
    s.sendall(b"CURR 0.5;:SENS:APER 0.1\n"); last=0
    for v in (1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,12,8,5):
        note(f"{v} V, fast against slow ADC"); s.sendall(f"VOLT {v};OUTP ON\n".encode()); time.sleep(2.6+.2*abs(v-last)); last=v
        a=[float(q("MEAS:VOLT?")) for _ in range(4)]; r=con("sense"); b=[float(q("MEAS:VOLT?")) for _ in range(4)]
        m=re.search(r"reads (-?[\d.]+) V",r); fa=sum(a+b)/8
        print(f"set {v:2}  slow {m and m[1]}  fast {fa:.5f}  fast-slow {(fa-float(m[1]))*1e3:+.2f} mV  spread {(max(a+b)-min(a+b))*1e3:.2f} mV",flush=True)
    print(q("SYST:FAUL?"))
finally:
    s.sendall(b"OUTP OFF;VOLT 0;:SENS:APER 0.01\n"); time.sleep(2); print("OUTP",q("OUTP?")); note("Done, output off")
