import serial,time,sys,subprocess
L="C:/Users/CIA/Documents/Lab Interface"
def kth():
    r=subprocess.run([L+"/.venv/Scripts/python.exe","tools/labctl.py","get","keithley_2000","fetch"],cwd=L,capture_output=True,text=True,timeout=20)
    return r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr.strip()[-200:]
s=serial.Serial("COM17",921600,timeout=0.05)
def cmd(c,wait=0.6):
    s.reset_input_buffer(); s.write((c+"\r").encode()); t=time.time(); b=b""
    while time.time()-t<wait: b+=s.read(4096)
    out=b.decode("ascii","replace").replace("\r","").strip()
    print("> "+out.replace("\n"," | "),flush=True)
def off():
    cmd("vout 0",0.3); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3)
try:
    print("keithley before:",kth(),flush=True)
    cmd("en lmr 1",0.8); cmd("iset ma 20"); cmd("range high"); cmd("en cos 1",1.5); cmd("faults")
    cmd("k1 1",0.8)
    for v in ["1","5","10"]:
        cmd("vout "+v,0.8); time.sleep(1.0)
        print(f"vout {v}: keithley {kth()}",flush=True); cmd("ads",0.8)
    cmd("faults")
finally:
    off(); time.sleep(0.5); print("after off: keithley",kth(),flush=True); cmd("faults")
