from cclib import *
con("clear"); con("range auto"); w("CURR 2"); w("VOLT 5"); kp("load_on","false"); kp("mode","CC"); T=time.strftime("%H%M%S")
def line(n,ma,sec=1.5):
    c,k,v=raw(sec,f"D:/pio-build/raw/raw-RH-{n}-{T}.bin"); s=stat(c,k,v); print(f"{n:14} set {ma:6} mA: raw {s['ma']:9.4f} mA sd {s['sd']:7.3f} range % {s['pct']} changes {s['ch']} in {sec} s | {q('MEAS?')} {q('SYST:FAUL?')}",flush=True)
try:
    time.sleep(8); w("OUTP ON"); time.sleep(1); line("off",0)
    for ma in (20,34,36,38,40,41,44,46,50,100,1000):
        kp("cc_set",ma/1000); kp("load_on","true"); time.sleep(1.2); line(f"a{ma}",ma, 4 if 30<ma<48 else 1)
    kp("cc_set",0.03); time.sleep(.8)
    for r in ("high","mid","high","mid"): con("range "+r); time.sleep(.3); line("f"+r+str(time.time())[-3:],30,1)
    for x in ("SENS:CURR:RANG 3","SENS:CURR:RANG 0.04"): w(x); time.sleep(.3); line("scpi"+x[15:],30,1)
    con("range auto"); time.sleep(.3); line("auto30",30,1)
finally: w("OUTP OFF"); kp("load_on","false"); con("range auto"); w("CURR 0.1")
