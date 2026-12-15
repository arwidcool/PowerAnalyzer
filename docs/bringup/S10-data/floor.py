# ripple floor with K1 open: board cut off from the posts, the scope sees probe + fixture + room pickup only
import sys, time, subprocess
exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
print("KP off:", lab("set", "kunkin_kp184", "load_on", "false"), flush=True)
cmd("k1 0", 0.8); time.sleep(15.0)
for tb in ([float(x) for x in sys.argv[1:]] or [2e-6, 0.005]):
    r = subprocess.run([sys.executable, "-u", "../../../tools/scope_meas.py", f"rip_floor_k1off_{tb*1e6:g}us.png", f"{tb}",
                        "ac", "bw20", "x1"], capture_output=True, text=True, timeout=90)
    ln = next((l for l in r.stdout.splitlines() if l.startswith("CH1")), r.stdout.strip()[-200:])
    print(f"K1 open  {tb*1e6:g} us/div  {ln}", flush=True)
cmd("faults", 0.5)
print("K1 left open, output disconnected", flush=True)
