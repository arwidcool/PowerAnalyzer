import asyncio, sys, time, re, statistics as st, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.35):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(4096).decode("ascii","replace")
def adc(ch, n=10):
    v = [float(m.group(1)) for _ in range(n) if (m := re.search(rf"IN{ch} \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd(f"adc {ch}", 0.15)))]
    return st.mean(v) if v else float("nan")
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(i, c): return (await lab.call("get", inst=i, cmd=c))["result"]
        async def s(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        st0 = [l.strip() for l in cmd("k1",0.4).splitlines() if "K1" in l]; print(st0, flush=True)
        if not any("closed" in l for l in st0):
            print("K1 not closed, stop"); return
        cmd("range high"); print(cmd("iset ma 3200").strip().splitlines()[1:2])
        z = adc(2); print(f"no load: IN2 {z*1000:.2f} mV", flush=True)
        try:
            for r in (2.5, 2.0, 1.67):
                await s("cr_set", r)
                if r == 2.5: await s("load_on", True)
                await asyncio.sleep(1.5)
                vk = await g("keithley_2000", "fetch"); il = await g("kunkin_kp184", "bulk_i"); i2 = adc(2)
                ldo = adc(3)/0.153976
                print(f"{r:4.2f} ohm: posts {vk:.4f} V  KP184 {il:.3f} A  board {(i2-z)/0.4*1000:7.1f} mA  VLDO(adc) {ldo:.3f} V", flush=True)
                f = cmd("faults",0.4); 
                if "live   : none" not in f: print(f); break
        finally:
            await s("load_on", False); await asyncio.sleep(0.3)
            print("load off:", await g("kunkin_kp184","load_state"), cmd("iset ma 20").strip().splitlines()[1:2], flush=True)
asyncio.run(main())
