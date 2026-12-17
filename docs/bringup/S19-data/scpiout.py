# output on and off by SCPI over Ethernet, 6 V, KP184 in CC, Keithley in series: board current against the Keithley
import subprocess,socket,time
NW=0x08000000; L=r"C:\Users\CIA\Documents\Lab Interface"
def lab(*c):
    r=subprocess.run([L+r"\.venv\Scripts\python.exe","tools/labctl.py",*c],cwd=L,stdin=subprocess.DEVNULL,capture_output=True,creationflags=NW,timeout=25); return r.stdout.decode("utf-8","replace").strip().splitlines()[-1:]
s=socket.create_connection(("192.168.0.104",5025),3); s.settimeout(4); f=s.makefile("rb")
def w(c): s.sendall((c+"\n").encode())
def q(c): w(c); return f.readline().decode().strip()
def board():
    a=[float(q("MEAS?").split(",")[1])*1e3 for _ in range(20)]; return sum(a)/20
print(q("*IDN?"),"| err",q("SYST:ERR?"),flush=True)
print("keithley",lab("get","keithley_2000","function"),"autorange",lab("set","keithley_2000","autorange_dci","true","--confirmed"),"filter",lab("get","keithley_2000","filter_dci"),flush=True)
try:
    lab("set","kunkin_kp184","load_on","false","--confirmed"); lab("set","kunkin_kp184","mode","CC","--confirmed")
    w("VOLT 6"); w("CURR 0.6"); w("OUTP ON"); time.sleep(2)
    print("on:",q("OUTP?"),"volt",q("MEAS:VOLT?"),"no load mA %.5f"%board(),"keithley",lab("get","keithley_2000","fetch"),"err",q("SYST:ERR?"),flush=True)
    for a in ("0.03","0.1","0.4"):
        lab("set","kunkin_kp184","cc_set",a,"--confirmed"); lab("set","kunkin_kp184","load_on","true","--confirmed"); time.sleep(2)
        b=board(); k=lab("get","keithley_2000","fetch"); print("set",a,"A  board mA %.4f"%b,"keithley",k,"volt",q("MEAS:VOLT?"),flush=True)
finally:
    lab("set","kunkin_kp184","load_on","false","--confirmed"); time.sleep(1); w("OUTP OFF"); time.sleep(1); w("VOLT 0")
    print("off:",q("OUTP?"),"volt",q("MEAS:VOLT?"),"faults",q("SYST:FAUL?"),"err",q("SYST:ERR?"),flush=True)
