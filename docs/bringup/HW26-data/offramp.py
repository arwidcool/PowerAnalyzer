# offramp.py <ramps>: the state the board locked up in: sampling off, output on, range commands and 5 to 5.4 V ramps. 12-16
src=open("G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/docs/bringup/HW26-data/rangestress.py",encoding="utf-8").read().split("lat=[]")[0]; exec(src)
for c in ("clear","vout 0","k1 0","range auto","iset ma 1000"): cmd(c)
cmd("range limit mid 40",.5,None); cmd("en lmr 1",.6,None); cmd("en cos 1",.9,None); cmd("acq start",.5,None); cmd("vout 5",.6,None); say(raw("acq stop",.4)[:80])
n=0
try:
    for n in range(N):
        cmd("vout 5"); time.sleep(.12); cmd("range time down" if n%100>49 else "range time"); cmd("vout 5.4"); time.sleep(.12 if n%2 else .4)
        if n%100==99: say(n+1,"ramps, alive")
except SystemExit as e: say(n,"ramps, then",e); end("silent")
say("DONE",N,"ramps, alive")
for c,w in (("acq",.4),("spi",.3),("vout 0",.5),("en cos 0",.2),("en lmr 0",.2),("faults",.3),("retain",.4)): say(f"[{c}]",raw(c,w)[:400])
