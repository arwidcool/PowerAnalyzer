"""hk.py mA secs - KP184 CC at mA, 5 V out: stream Keithley posts voltage, the board's range report and pin truth."""
import asyncio, re, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
ma, secs = float(sys.argv[1]), float(sys.argv[2])
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.3):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(i, c): return (await lab.call("get", inst=i, cmd=c))["result"]
        async def ks(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        if "closed" not in cmd("k1"): print("K1 not closed, stop"); return
        cmd("iset ma 100")
        print(f"no load: posts {await g('keithley_2000', 'fetch'):.4f} V", flush=True)
        await ks("mode", "CC"); await ks("cc_set", ma / 1000)
        try:
            await ks("load_on", True); t0 = time.time()
            while time.time() - t0 < secs:
                v = await g("keithley_2000", "fetch")
                r = [l.strip() for l in cmd("range").splitlines() if "pump" in l]
                m = re.search(r"IN3 \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd("adc 3", 0.12))
                vl = float(m.group(1)) / 0.153976 if m else float("nan")
                held = "HELD" if r and "held high" in r[0] else "auto"
                pins = r[0].split("|")[-2].strip() if r else "?"
                print(f"{time.time()-t0:4.1f} s  posts {v:.4f} V  VLDO {vl:.3f} V  {held}  pins: {pins}", flush=True)
            print("\n".join(cmd("hold").strip().splitlines()[1:3]), flush=True)
            print("faults:", cmd("faults").strip().splitlines()[1:2], flush=True)
        finally:
            await ks("load_on", False); await asyncio.sleep(0.3); await ks("mode", "CR")
            print("load off:", await g("kunkin_kp184", "load_state"), cmd("iset ma 20").strip().splitlines()[1:2], flush=True)

asyncio.run(main())
