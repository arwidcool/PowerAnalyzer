"""s85.py - S8.5 range-change step: CH1 = OUT+ at the posts, 10x, AC, 20 mV/div, BWL 20 MHz. 5 V out, range auto.
Four KP184 events, one SINGLE capture each (load up triggers on a fall, load down on a rise), streams the step size
and saves a screenshot per event. Load off and CR mode at the end."""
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
def wave():
    w(":WAV:SOUR CHAN2"); w(":WAV:MODE NORM"); w(":WAV:FORM BYTE")
    p = [float(x) for x in q(":WAV:PRE?").split(",")]
    w(":WAV:DATA?"); b = block()
    return [p[5] + i * p[4] for i in range(len(b))], [(v - p[8] - p[9]) * p[7] for v in b]

for c in (":STOP", ":CHAN1:DISP OFF", ":CHAN2:DISP ON", ":CHAN2:PROB 10", ":CHAN2:COUP AC", ":CHAN2:BWL 20M"): w(c)
time.sleep(0.4)
w(":CHAN2:SCAL 0.02"); w(":CHAN2:OFFS 0"); w(":TIM:SCAL 5e-4"); w(":TIM:OFFS 2e-3")
w(":ACQ:TYPE NORM"); w(":TRIG:MODE EDGE"); w(":TRIG:COUP HFR"); w(":TRIG:EDGE:SOUR CHAN2"); w(":TRIG:SWE NORM")
time.sleep(0.4)
print(f"CH1 {q(':CHAN2:SCAL?')} V/div {q(':CHAN2:COUP?')} probe {q(':CHAN2:PROB?')} | tb {q(':TIM:SCAL?')}", flush=True)

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def ks(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        if "closed" not in cmd("k1"): print("K1 not closed, stop"); return
        cmd("iset ma 100"); cmd("range auto"); cmd("vout 5", 1.5)
        await ks("load_on", False); await ks("mode", "CC")
        # (name, setup cc mA or None = off, step to cc mA or None = off, trigger slope)
        ev = [("low->mid", None, 1.0, "POS"), ("mid->low", 1.0, None, "NEG"),
              ("mid->high", 20.0, 40.0, "POS"), ("high->mid", 40.0, 20.0, "NEG")]
        try:
            for name, a, b, slope in ev:
                if a is None: await ks("load_on", False)
                else: await ks("cc_set", a / 1000); await ks("load_on", True)
                await asyncio.sleep(1.5)
                w(f":TRIG:EDGE:SLOP {slope}"); w(f":TRIG:EDGE:LEV {-0.005 if slope == "NEG" else 0.005}")
                w(":SING"); await asyncio.sleep(0.4)
                if b is None: await ks("load_on", False)
                else: await ks("cc_set", b / 1000); await ks("load_on", True)
                await asyncio.sleep(1.0)
                if q(":TRIG:STAT?") != "STOP":
                    print(f"{name}: no trigger (step under 5 mV?)", flush=True); w(":STOP"); continue
                t, v0 = wave(); dt = t[1] - t[0]; k = max(1, int(50e-6 / dt))
                v = [sum(v0[i:i + k]) / k for i in range(0, len(v0) - k)]
                base = sum(v[:len(v) // 6]) / (len(v) // 6)
                lo, hi = min(v) - base, max(v) - base
                tail = sum(v[-len(v) // 6:]) / (len(v) // 6) - base
                print(f"{name}: dip {lo*1000:+.1f} mV, peak {hi*1000:+.1f} mV, end {tail*1000:+.1f} mV (vs before, 50 us smoothed, trig coup " + q(":TRIG:COUP?") + ")", flush=True)
                w(":DISP:DATA? PNG"); open(SC + f"s85_{name.replace('->', '_')}.png", "wb").write(block())
            print("faults:", cmd("faults").strip().splitlines()[1:2], flush=True)
        finally:
            await ks("load_on", False); await asyncio.sleep(0.3); await ks("mode", "CR")
            print("load off, CR; ", cmd("iset ma 20").strip().splitlines()[1:2], flush=True)

asyncio.run(main())
