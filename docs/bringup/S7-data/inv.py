import asyncio, sys, time, re, statistics as st, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.35):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(2048).decode("ascii","replace")
def in1(n=10):
    v = [float(m.group(1)) for _ in range(n) if (m := re.search(r"IN1 \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd("adc 1", 0.15)))]
    return st.mean(v)
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def k(): await asyncio.sleep(1.2); return (await lab.call("get", inst="keithley_2000", cmd="fetch"))["result"]
        steps = [("low, K1 closed, pump on", ["range low", "k1 1"]),
                 ("low, K1 open",            ["k1 0"]),
                 ("low, K1 closed again",    ["k1 1"]),
                 ("mid, K1 closed",          ["range mid"]),
                 ("high, K1 closed",         ["range high"]),
                 ("low, pump OFF",           ["range low", "pump 0"]),
                 ("low, pump on again",      ["pump 1"])]
        for name, cs in steps:
            for c in cs: cmd(c)
            v = await k(); i = in1()
            print(f"{name:26s} drop {v*1000:9.3f} mV   IN1 {i*1000:7.2f} mV", flush=True)
        cmd("range high")
asyncio.run(main())
