"""mid3.py V1 [V2 ...] - S8.3 mid/high trip: per output voltage, KP184 CC staircase 20 -> 40 -> 20 mA
(0.5 mA steps in 24-36 mA, 1 mA outside), hold off so the comparators show raw. Streams every step:
MID_CMP pin, MID_CMP edges during the step, KP184 and board current. Hold back on and load off at the end."""
import asyncio, re, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
volts = [float(v) for v in sys.argv[1:]]
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.3):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
def cmpline():
    l = [x for x in cmd("cmp", 0.3).splitlines() if "edges" in x]
    m = re.search(r"MID_CMP (high|low).*edges (\d+) / (\d+)", l[0]) if l else None
    return (m.group(1), int(m.group(3))) if m else ("?", 0)
def in2():
    v = [float(m.group(1)) for _ in range(4) if (m := re.search(r"IN2 \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd("adc 2", 0.12)))]
    return sum(v) / len(v) if v else float("nan")
up = [20, 21, 22, 23] + [24 + 0.5 * i for i in range(25)] + [37, 38, 39, 40]
seq = up + up[-2::-1]

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(i, c): return (await lab.call("get", inst=i, cmd=c))["result"]
        async def ks(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        if "closed" not in cmd("k1"): print("K1 not closed, stop"); return
        cmd("iset ma 100"); cmd("range auto"); cmd("hold off")
        try:
            for vo in volts:
                cmd(f"vout {vo}", 1.5); z = in2()
                print(f"=== {vo} V: posts {await g('keithley_2000', 'fetch'):.4f} V, IN2 zero {z*1000:.2f} mV", flush=True)
                await ks("mode", "CC"); await ks("cc_set", seq[0] / 1000); await ks("load_on", True); await asyncio.sleep(1.0)
                trips = []; prev = None
                for i, ma in enumerate(seq):
                    await ks("cc_set", ma / 1000); cmd("cmp clear", 0.1); await asyncio.sleep(0.3)
                    st, ed = cmpline(); ik = await g("kunkin_kp184", "bulk_i") * 1000
                    d = "up  " if i < len(up) else "down"
                    print(f"{vo:4.1f} V {d} set {ma:5.1f} mA  KP184 {ik:6.2f} mA  MID_CMP {st:4s} edges {ed}", flush=True)
                await ks("load_on", False); await asyncio.sleep(0.5)
                f = cmd("faults", 0.3); print("faults:", "none" if "live   : none" in f else f, flush=True)
                if "live   : none" not in f: return
        finally:
            await ks("load_on", False); await asyncio.sleep(0.3); await ks("mode", "CR")
            cmd("hold on"); cmd("vout 0", 0.5); cmd("k1 0")
            print("load off:", await g("kunkin_kp184", "load_state"), cmd("iset ma 20").strip().splitlines()[1:2], "hold on, output off", flush=True)

asyncio.run(main())
