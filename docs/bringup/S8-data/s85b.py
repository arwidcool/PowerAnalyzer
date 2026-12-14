"""s85b.py - free-running look at OUT+ (CH1, AC, 20 mV/div): VPP/VMAX/VMIN with the load steady, and while the
KP184 toggles across mid/high (20 <-> 40 mA) and low/mid (off <-> 1 mA). Streams, saves s85b.png."""
import asyncio, socket, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
SC = "C:/Users/CIA/AppData/Local/Temp/claude/9f86ede73636c5f1/1cc4ab75-e707-4fb5-8e28-0cc2cc8c84c0/scratchpad/"
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.3):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
s = socket.create_connection(("192.168.0.130", 5555), timeout=5)
def w(c): s.sendall((c + "\n").encode())
def q(c):
    w(c); d = b""
    while not d.endswith(b"\n"): d += s.recv(65536)
    return d.decode().strip()
def block():
    d = b""
    while True:
        d += s.recv(65536)
        if len(d) > 2:
            n = int(d[1:2])
            if len(d) >= 2 + n and len(d) >= 2 + n + int(d[2:2 + n]): break
    n = int(d[1:2]); return d[2 + n:2 + n + int(d[2:2 + n])]
w(":TRIG:SWE AUTO"); w(":TIM:SCAL 0.02"); w(":TIM:OFFS 0"); w(":RUN")
for k in ("VPP", "VMAX", "VMIN"): w(f":MEAS:ITEM {k},CHAN1")
def meas(tag):
    time.sleep(0.6)
    print(f"{tag}: VPP {q(':MEAS:ITEM? VPP,CHAN1')}  VMAX {q(':MEAS:ITEM? VMAX,CHAN1')}  VMIN {q(':MEAS:ITEM? VMIN,CHAN1')}", flush=True)

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def ks(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        if "closed" not in cmd("k1"): print("K1 not closed, stop"); return
        cmd("iset ma 100"); cmd("vout 5", 1.5); await ks("mode", "CC")
        try:
            meas("no load, 5 V")
            await ks("cc_set", 0.020); await ks("load_on", True); meas("20 mA steady")
            for i in range(4):
                await ks("cc_set", 0.040); await asyncio.sleep(0.15); await ks("cc_set", 0.020); await asyncio.sleep(0.15)
            meas("toggling 20 <-> 40 mA")
            w(":STOP"); w(":DISP:DATA? PNG"); open(SC + "s85b.png", "wb").write(block()); w(":RUN")
            await ks("cc_set", 0.001)
            for i in range(4):
                await ks("load_on", False); await asyncio.sleep(0.15); await ks("load_on", True); await asyncio.sleep(0.15)
            meas("toggling off <-> 1 mA")
        finally:
            await ks("load_on", False); await asyncio.sleep(0.3); await ks("mode", "CR")
            print("load off, CR;", cmd("iset ma 20").strip().splitlines()[1:2], flush=True)

asyncio.run(main())
