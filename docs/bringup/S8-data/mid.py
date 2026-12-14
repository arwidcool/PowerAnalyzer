"""mid.py vout lo_mA hi_mA step_mA - S8.2: KP184 CC staircase up then down, range auto; logs MID_CMP and current."""
import asyncio, re, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
vout, lo, hi, st = (float(x) for x in sys.argv[1:5])
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.35):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
def mid():
    r = cmd("range", 0.3); m = re.search(r"MID_CMP (high|low)", r); return m.group(1) if m else "?"
def in2():
    v = [float(m.group(1)) for _ in range(6) if (m := re.search(r"IN2 \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd("adc 2", 0.12)))]
    return sum(v) / len(v) if v else float("nan")

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(c): return (await lab.call("get", inst="kunkin_kp184", cmd=c))["result"]
        async def ks(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        k1 = cmd("k1"); print([l.strip() for l in k1.splitlines() if "K1" in l][:1], flush=True)
        if "closed" not in k1: print("K1 not closed, stop"); return
        cmd("iset ma 100"); cmd("range auto"); cmd(f"vout {vout}", 1.5)
        z = in2(); print(f"no load: MID_CMP {mid()}, IN2 {z*1000:.2f} mV", flush=True)
        await ks("mode", "CC"); await ks("cc_set", lo / 1000)
        n = int(round((hi - lo) / st)); seq = [lo + i * st for i in range(n + 1)]; seq += seq[-2::-1]
        prev, trips = None, []
        try:
            await ks("load_on", True); await asyncio.sleep(1.0)
            for i, ma in enumerate(seq):
                await ks("cc_set", ma / 1000); await asyncio.sleep(0.6)
                m = mid(); ik = await g("bulk_i"); ib = (in2() - z) / 0.4 * 1000
                up = i <= n
                if m != prev:
                    print(f"{'up  ' if up else 'down'} set {ma:5.1f} mA  KP184 {ik*1000:6.2f} mA  board {ib:6.2f} mA  MID_CMP {m}", flush=True)
                    if prev is not None: trips.append((up, ik * 1000, ib))
                prev = m
                if "live   : none" not in cmd("faults", 0.3): print("FAULT:", cmd("faults")); break
            print("trips (dir, KP184 mA, board mA):", [(("up" if u else "down"), round(a, 2), round(b, 2)) for u, a, b in trips])
            print(cmd("cmp", 0.5).strip().splitlines()[1:2])
        finally:
            await ks("load_on", False); await asyncio.sleep(0.3); await ks("mode", "CR")
            print("load off:", await g("load_state"), cmd("iset ma 20").strip().splitlines()[1:2], flush=True)

asyncio.run(main())
