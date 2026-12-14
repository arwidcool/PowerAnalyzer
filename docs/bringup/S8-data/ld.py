import asyncio, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.35):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii","replace")
def held(): return "not held" not in cmd("hold", 0.3)
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(i, c): return (await lab.call("get", inst=i, cmd=c))["result"]
        async def s(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        print(cmd("k1").strip().splitlines()[1:2]); print(cmd("iset ma 500").strip().splitlines()[1:2])
        cmd("range auto"); cmd("vout 3.22", 1.0)
        t0 = time.time()
        while not held() and time.time() - t0 < 8: time.sleep(0.2)
        print("before step:", cmd("hold").strip().splitlines()[1:2], f"posts {await g('keithley_2000','fetch'):.4f} V", flush=True)
        cmd("cmp clear")
        try:
            await s("cr_set", 20.0); await s("load_on", True); await asyncio.sleep(1.0)
            print("\n".join(cmd("cmp", 0.6).strip().splitlines()[1:12]))
            print("hold:", cmd("hold").strip().splitlines()[1:2]); print("range:", cmd("range").strip().splitlines()[1:2])
            print(f"loaded: posts {await g('keithley_2000','fetch'):.4f} V  KP184 {await g('kunkin_kp184','bulk_i'):.4f} A", flush=True)
            print("faults:", cmd("faults").strip().splitlines()[1:3])
        finally:
            await s("load_on", False); await asyncio.sleep(0.5)
            print("load off:", await g("kunkin_kp184","load_state"), cmd("iset ma 20").strip().splitlines()[1:2], flush=True)
asyncio.run(main())
