# LDO on, LOW range: the board's reading with the output relay open, then closed, KP184 off. uA
src=open("allz.py",encoding="utf-8").read().split("try:")[0]; exec(src)
def now(t): open("D:/pio-build/tmp/now.txt","w").write(t)
try:
    print("LDO off %.3f uA"%m(60),flush=True)
    c("vout 0");c("k1 0");c("iset ma 100");c("en lmr 1",.3);c("en cos 1",.6)
    for v in (5,9,12,15):
        c(f"vout {v}",3); now(f"{v} V, relay open"); time.sleep(4); a=m(60); c("k1 1",.2); now(f"{v} V, relay closed"); time.sleep(4); b=m(60); c("k1 0",.2)
        print(f"{v:3} V  LDO on, relay open {a:7.3f} uA   relay closed {b:7.3f} uA",flush=True)
finally:
    for x in("k1 0","vout 0","en cos 0","en lmr 0","iset ma 0"): c(x,.3)
    now("Done, output off"); print(" ".join(c("faults").split())[:110])
