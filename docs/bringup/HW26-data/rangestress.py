# catch.py <switches>: LOW/MID switches until the first fault, then everything the board still says. 12-16
import sys
src=open("G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/docs/bringup/HW26-data/rangetime.py",encoding="utf-8").read().split("try:")[0]; exec(src)
t0=time.time()
def say(*a): print(f"{time.time()-t0:7.2f}",*a,flush=True)
def raw(c,w):
    s.write((c+"\r").encode()); t=time.perf_counter(); b=b""
    while time.perf_counter()-t<w: b+=s.read(4096)
    return " ".join(b.decode("utf-8","replace").split())
def end(why):
    say("STOP:",why)
    for c,w in (("",.3),("acq",.4),("spi",.3),("range extend",.4),("faults",.4),("vout",.3)): say(f"[{c}]",raw(c,w)[:700] or "SILENT")
    for i in range(12): say("alive" if raw("",.5) else "SILENT",i)
    raise SystemExit
lat=[]
for c in ("clear","vout 0","k1 0","range auto","iset ma 1000"): cmd(c)
cmd("range limit mid 40",.5,None); cmd("en lmr 1",.6,None); cmd("en cos 1",.9,None); cmd("acq start",.5,None); cmd("vout 5",.6,None)
miss=bad=0   # miss: damaged lines in a row, bad: all of them
for k in range(N):
    for arm in ("range time","range time down"):
        try:
            for c in ("vout 5",): 
                q=cmd(c)
                if "ACQ STOP" in q: say(q); end("acq stop in setup")
            time.sleep(.12); q=cmd(arm)
            if "ACQ STOP" in q: say(q); end("acq stop at arm")
            s.reset_input_buffer(); s.write(b"vout 5.4\r"); r=wait()
        except SystemExit as e:
            say(k,arm,"exit",e); end("silent")
        if "ACQ STOP" in r: say(k,arm,repr(r[-300:])); end("acq stop in ramp")
        m=re.search(r"first (-?\d+), DAC (-?\d+), pause (\d+)",r); g=re.search(r"frame \+(\d+)",r)
        if not m or not g:
            miss+=1; bad+=1; say(k,arm,"no mark",repr(r[-160:]))
            if miss>2 or not r: end("no marks")
            continue
        miss=0; f,d,p=map(int,m.groups()); lat.append((-f+(p if f<d else 0))*1.25+int(g.group(1))/200)
        if lat[-1]>13.5: say(f'SLOW {lat[-1]:.2f}',repr(r[r.index('range time'):][:520]))
    if k%50==49: say(k+1,"each way, worst",f"{max(lat):.2f} us, over 15: {sum(x>15 for x in lat)}")
say("DONE",len(lat),"switches timed,",bad,"damaged lines,","switches, worst",f"{max(lat):.2f} us, over 15: {sum(x>15 for x in lat)}, sorted top",[round(x,2) for x in sorted(lat)[-6:]])
for c,w in (("acq",.4),("acq stats",.6),("spi",.3),("range extend",.4),("vout 0",.5),("acq stop",.3),("en cos 0",.2),("en lmr 0",.2),("faults",.3)): say(f"[{c}]",raw(c,w)[:700])
