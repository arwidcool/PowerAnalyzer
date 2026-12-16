# HW-26 26.17: pump locked to the ADC, 400 kHz 16 %. K1 open, LOW: pump voltage over OUT+, then mean and rms against the sample point, 5 V.
import re, time
exec(open(__file__.replace("\\","/").replace("HW26-data/pumpsync.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def st(tag,v):
    cmd("acq stats",0.3); time.sleep(0.5); o=cmd("acq stats",0.6).replace("\n"," ")
    m=re.search(r"I mean .*?rms [\d.]+ \w+",o); u=re.search(r"OUT\+ mean ([\d.]+).*?rms ([\d.]+ \w+)",o); g=re.search(r"pauses.*?gaps \d+",o)
    print(f"## {tag}: {m.group(0) if m else 'no reading'} | OUT+ {u.group(1) if u else '?'} rms {u.group(2) if u else '?'} | {g.group(0) if g else ''}",flush=True)
    if not u or abs(float(u.group(1))-v)>0.1: raise SystemExit("output not at the setpoint, stopped")
try:
    cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("range low",0.5); cmd("acq start",1.2)
    for v in (15,5):
        cmd(f"vout {v}",1.0); print("##",v,"V:",cmd("pump 1",0.6).replace("\n"," "),flush=True)
    for ns in list(range(0,2500,200))+[0]: cmd(f"pump phase {ns}",0.3); st(f"5 V phase {ns} ns",5)
    print("##",cmd("pump 0",0.6).replace("\n"," ")); cmd("pump test 1",0.4); print("##",cmd("pump 0",0.6).replace("\n"," ")); st("5 V pump off, test mode",5); print("##",cmd("pump test 0",0.8).replace("\n"," ")); cmd("acq stop",0.6)
finally:
    cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3); cmd("faults",0.4)
