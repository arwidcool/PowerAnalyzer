import asyncio, sys, time, re, statistics as st, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.35):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(2048).decode("ascii","replace")
def in2(n=20):
    v = [float(m.group(1)) for _ in range(n) if (m := re.search(r"IN2 \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd("adc 2", 0.15)))]
    return st.mean(v)
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(inst, c): return (await lab.call("get", inst=inst, cmd=c))["result"]
        for c in ("range high", "vout 5", "iset ma 200"): print(cmd(c, 0.5).strip().splitlines()[-2:-1], flush=True)
        r = cmd("k1 1", 0.6); print([l.strip() for l in r.splitlines() if "K1" in l or "refused" in l], flush=True)
        await asyncio.sleep(0.5)
        z = in2(); vk0 = await g("keithley_2000", "fetch")
        print(f"load off: posts {vk0:.4f} V  IN2 {z*1000:.2f} mV", flush=True)
        await lab.call("set", inst="kunkin_kp184", cmd="load_on", value=True, confirmed=True)
        await asyncio.sleep(1.5)
        vk = await g("keithley_2000", "fetch"); il = await g("kunkin_kp184", "bulk_i"); i2 = in2()
        r = cmd("k1", 0.4).strip().splitlines()
        print(f"load on : posts {vk:.4f} V  KP184 {il} A  IN2 {i2*1000:.2f} mV (expect 90.1)  board {[l.strip() for l in r if 'K1' in l]}", flush=True)
        print(f"IN2 step {(i2-z)*1000:.2f} mV = {(i2-z)/0.4*1000:.1f} mA", flush=True)
        await lab.call("set", inst="kunkin_kp184", cmd="load_on", value=False, confirmed=True)
        await asyncio.sleep(0.5)
        print("load off again:", await g("kunkin_kp184", "load_state"), cmd("iset ma 20", 0.4).strip().splitlines()[1:2], flush=True)
asyncio.run(main())
