# HW-26: why forced LOW reads no current at 10 V, K1 open. Step the voltage up in forced LOW, then set the range at the voltage.
import re, time
exec(open(__file__.replace("\\","/").replace("HW26-data/low10.py","F27-data/ramptest.py"),encoding="utf-8").read().split("try:")[0])
def st(tag):
    cmd("acq stats",0.3); time.sleep(0.4); o=cmd("acq stats",0.6).replace("\n"," ")
    m=re.search(r"I mean .*?rms [\d.]+ \w+",o); u=re.search(r"OUT\+ mean ([\d.]+)",o)
    print(f"## {tag}: {m.group(0) if m else 'no reading'} | OUT+ {u.group(1) if u else '?'} | {cmd('range',0.4)}".replace("\n"," "),flush=True)
try:
    cmd("help",1.0); cmd("clear",0.3); cmd("vout 0",0.3); cmd("en lmr 1",0.8); cmd("iset ma 100"); o=cmd("en cos 1",1.5)
    if "PASS" not in o: raise SystemExit("LDO not on")
    cmd("range low",0.5); cmd("acq start",1.2)
    for v in (2,3,4,5,6,7,8,9,10,12,15): cmd(f"vout {v}",1.2); st(f"LOW {v} V")
    cmd("vout 10",1.5); st("LOW 10 V from 15")
    cmd("range mid",0.6); st("MID 10 V"); cmd("range low",0.8); st("LOW 10 V after mid")
    cmd("vout 5",1.5); st("LOW 5 V from 10")
    cmd("range auto",0.8); st("AUTO 5 V"); cmd("vout 10",1.5); st("AUTO 10 V"); cmd("acq stop",0.5)
finally:
    cmd("range auto",0.3); cmd("vout 0",1.0); cmd("k1 0",0.3); cmd("en cos 0",0.3); cmd("en lmr 0",0.3); print(cmd("faults",0.4))
