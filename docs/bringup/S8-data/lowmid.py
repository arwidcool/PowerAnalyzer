"""lowmid.py - S8.3 low/mid trip with a pot on the posts. Output off: Keithley reads the pot (ohms).
Then Keithley to DCV, output on, sweep vout so I = V/R goes 0.30 -> 0.38 mA and back (hold off, raw comparator).
Streams each step: posts V, I = V/R, HIGH_CMP level, edges. Output off and Keithley back to ohms at the end."""
import asyncio, re, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.3):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(i, c): return (await lab.call("get", inst=i, cmd=c))["result"]
        async def kset(c, v): await lab.call("set", inst="keithley_2000", cmd=c, value=v, confirmed=True)
        cmd("vout 0", 0.5); cmd("k1 0", 0.5)
        await kset("function", "RES"); await asyncio.sleep(1.5)
        r = float(await g("keithley_2000", "fetch")); print(f"pot {r:.1f} ohm (output off)", flush=True)
        if not 2000 < r < 45000: print("pot out of range (2k..45k), stop", flush=True); return
        await kset("function", "VOLT:DC"); await asyncio.sleep(1.0)
        vs = [round(r * (0.30e-3 + i * 2.5e-6), 3) for i in range(33)]
        if vs[-1] > 15.0: print(f"sweep would need {vs[-1]} V, stop", flush=True); return
        cmd("iset ma 20"); cmd("range auto"); cmd("hold off"); cmd(f"vout {vs[0]}", 0.5); cmd("k1 1", 0.8)
        try:
            for d, seq in (("up  ", vs), ("down", vs[::-1])):
                for v in seq:
                    cmd(f"vout {v}", 0.2); cmd("cmp clear", 0.1); await asyncio.sleep(0.4)
                    l = [x for x in cmd("cmp", 0.3).splitlines() if "edges" in x]
                    m = re.search(r"HIGH_CMP (high|low).*edges (\d+) /", l[0]) if l else None
                    vp = float(await g("keithley_2000", "fetch"))
                    st, ed = (m.group(1), m.group(2)) if m else ("?", "?")
                    rng = "low" if st == "high" else "mid"
                    print(f"{d} set {v:6.3f} V  posts {vp:7.4f} V  I {vp / r * 1e3:6.4f} mA  HIGH_CMP {st:4s} ({rng})  edges {ed}", flush=True)
            print("faults:", cmd("faults").strip().splitlines()[1:2], flush=True)
        finally:
            cmd("vout 0", 0.5); cmd("k1 0", 0.5); cmd("hold on")
            await kset("function", "RES")
            print("output off, hold on, Keithley on ohms", flush=True)

asyncio.run(main())
