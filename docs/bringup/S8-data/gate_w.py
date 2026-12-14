"""gate.py tries - owner-ordered (2026-12-14): CH1 MID_CMP DC 1 V/div, CH2 2R bypass FET gate DC 2 V/div, 10x,
SINGLE on CH1 falling. Steps the KP184 to 20 ohm per try, repeats until both channels show a real edge."""
import asyncio, socket, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
SC = "C:/Users/CIA/AppData/Local/Temp/claude/9f86ede73636c5f1/1cc4ab75-e707-4fb5-8e28-0cc2cc8c84c0/scratchpad/"
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.35):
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
def wave(ch):
    w(f":WAV:SOUR CHAN{ch}"); w(":WAV:MODE NORM"); w(":WAV:FORM BYTE")
    p = [float(x) for x in q(":WAV:PRE?").split(",")]
    w(":WAV:DATA?"); b = block()
    xi, xo, yi, yo, yr = p[4], p[5], p[7], p[8], p[9]
    return [xo + i * xi for i in range(len(b))], [(v - yo - yr) * yi for v in b]
def cross(t, v, lvl, rising):
    for i in range(1, len(v)):
        if (v[i-1] < lvl <= v[i]) if rising else (v[i-1] > lvl >= v[i]):
            return t[i]
    return None
for c in (":STOP", ":CHAN1:DISP ON", ":CHAN2:DISP ON", ":CHAN1:PROB 10", ":CHAN2:PROB 10", ":CHAN1:COUP DC",
          ":CHAN2:COUP DC", ":CHAN2:BWL OFF", ":CHAN1:BWL OFF"): w(c)
time.sleep(0.5)
w(":CHAN1:SCAL 1"); w(":CHAN1:OFFS -1.65"); w(":CHAN2:SCAL 2"); w(":CHAN2:OFFS -8")
w(":TIM:SCAL 5e-5"); w(":TIM:OFFS 1.5e-4")
w(":TRIG:MODE EDGE"); w(":TRIG:EDGE:SOUR CHAN1"); w(":TRIG:EDGE:SLOP NEG"); w(":TRIG:EDGE:LEV 1.65"); w(":TRIG:SWE NORM")
time.sleep(0.5)
print(f"CH1 {q(':CHAN1:SCAL?')} V/div off {q(':CHAN1:OFFS?')} | CH2 {q(':CHAN2:SCAL?')} V/div off {q(':CHAN2:OFFS?')} | tb {q(':TIM:SCAL?')}", flush=True)

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def ks(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        cmd("iset ma 500"); cmd("range auto"); cmd("vout 3.22", 1.0); await ks("cr_set", 20.0)
        try:
            for k in range(int(sys.argv[1])):
                await ks("load_on", False); await asyncio.sleep(1.5)
                w(":SING"); await asyncio.sleep(0.5)
                await ks("load_on", True); await asyncio.sleep(1.0)
                st = q(":TRIG:STAT?")
                if st != "STOP":
                    print(f"try {k+1}: no trigger ({st}), CH1 not on MID_CMP?", flush=True); w(":STOP"); await asyncio.sleep(2); continue
                t1, v1 = wave(1); t2, v2 = wave(2)
                a = cross(t1, v1, 1.65, False); lo, hi = min(v2), max(v2)
                b10 = cross(t2, v2, lo + 0.1 * (hi - lo), True)
                b50 = cross(t2, v2, lo + 0.5 * (hi - lo), True)
                b90 = cross(t2, v2, lo + 0.9 * (hi - lo), True)
                print(f"try {k+1}: CH1 {min(v1):.2f}..{max(v1):.2f} V, CH2 gate {lo:.2f}..{hi:.2f} V", flush=True)
                if hi - lo < 4 or a is None or b50 is None:
                    print("   no gate edge, CH2 not on the gate?", flush=True); await asyncio.sleep(2); continue
                us = lambda x: (x - a) * 1e6 if x is not None else float("nan")
                print(f"   MID_CMP fall -> gate 10% {us(b10):.2f} us, 50% {us(b50):.2f} us, 90% {us(b90):.2f} us", flush=True)
                w(":DISP:DATA? PNG"); open(SC + "gate2.png", "wb").write(block()); print("   saved gate1.png"); break
        finally:
            await ks("load_on", False); await asyncio.sleep(0.3); cmd("iset ma 20"); print("load off, ISET 20 mA", flush=True)

asyncio.run(main())
