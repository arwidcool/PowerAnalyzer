import asyncio, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.5):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w)
    out = [l.strip() for l in ser.read(4096).decode("ascii","replace").replace("\r","").splitlines()[1:] if l.strip() and l.strip() != ">"]
    print(f"> {c:12s} " + " | ".join(out), flush=True)
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def setk(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        async def show(tag):
            await asyncio.sleep(1.0)
            vk = (await lab.call("get", inst="keithley_2000", cmd="fetch"))["result"]
            il = (await lab.call("get", inst="kunkin_kp184", cmd="bulk_i"))["result"]
            print(f"  [{tag}] posts {vk:.4f} V  KP184 {il} A", flush=True)
        for c in ("en lmr 1", "iset ma 200", "pump 1", "range high", "vout 0"): cmd(c)
        cmd("en cos 1", 2.5); cmd("vout 5", 1.0); cmd("k1 1"); cmd("pump", 0.6)
        await setk("cr_set", 50); await setk("load_on", True); await show("50 ohm")
        cmd("pump 0"); cmd("pump")
        await setk("cr_set", 1000); await show("1 kohm")
        cmd("pump 0"); cmd("pump"); await show("1 kohm, pump off")
        cmd("pump 1"); await setk("load_on", False); cmd("iset ma 20"); cmd("pump")
asyncio.run(main())
