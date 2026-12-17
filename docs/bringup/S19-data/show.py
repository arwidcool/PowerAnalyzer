# for the live page: voltages x loads, about 7 s each. Board against the Keithley in series, range as the board reports it
import time
src=open(__file__.replace("show.py","scpiout.py"),encoding="utf-8").read().split('print(q("*IDN?")')[0]; exec(src)
def now(t): open("D:/pio-build/tmp/now.txt","w").write(t)
def kd(): return lab("get","keithley_2000","fetch")
lab("set","kunkin_kp184","load_on","false","--confirmed"); lab("set","kunkin_kp184","mode","CC","--confirmed")
t00=time.time()
try:
    w("VOLT 5"); w("CURR 1.5"); w("OUTP ON"); time.sleep(1)
    for v in ("5","9","12","15"):
        w("VOLT "+v)
        for a in ("0","0.03","0.15","1"):
            t=time.time(); now("%s V, %s"%(v,"no load" if a=="0" else a+" A"))
            if a!="0":
                lab("set","kunkin_kp184","cc_set",a,"--confirmed"); lab("set","kunkin_kp184","load_on","true","--confirmed")
            time.sleep(3); b=board(); r=q("MEAS?").split(","); k=kd()
            print("%5.0fs %s V set %s A  board mA %.5f  keithley %s  volt %s  range %s"%(time.time()-t00,v,a,b,k,r[0],r[4] if len(r)>4 else r),flush=True)
            if q("OUTP?")!="1": raise SystemExit("output went off: "+q("SYST:FAUL?"))
            time.sleep(max(0,7-(time.time()-t)))
        lab("set","kunkin_kp184","load_on","false","--confirmed")
finally:
    lab("set","kunkin_kp184","load_on","false","--confirmed"); time.sleep(.5); w("OUTP OFF"); time.sleep(1); w("VOLT 0")
    now("Done, output off"); print("off:",q("OUTP?"),"faults",q("SYST:FAUL?"),"err",q("SYST:ERR?"),flush=True)
