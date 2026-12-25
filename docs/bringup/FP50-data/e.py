from h2 import *
def F(b): return 1 if ui()[0]>>b&1 else 0
try:
    log('logic',r('logic'),'flags',u())
    key(4,3)
    if not F(6): key(6); time.sleep(.3)
    log('inputs key: on flag',F(6),r('logic')); key(6); time.sleep(.3); log('inputs key again: on flag',F(6),r('logic')); 
    turn(-6); turn(2); key(12); turn(0); key(7); key(4,3)
    # source, edge, before trigger: choose each input, arm by the side key, make an edge by switching the level shifter off or on
    key(5); time.sleep(.3); log('ARM: armed',F(10),'inputs',F(6),r('logic')); key(5); time.sleep(.3); log('STOP: armed',F(10))
    for src in range(8):
        for edge in range(2):
            h0=F(11); key(5); time.sleep(.2); a=F(10); con('logic off',.2); time.sleep(.2); a2=F(10); hit=F(11)!=h0
            if not hit: con('logic on',.2); time.sleep(.2); hit=F(11)!=h0
            log('D%d'%src,('rise','fall')[edge],'armed',a,'after shifter off/on: triggered',hit,'armed',F(10),r('logic')[-60:])
            if F(10): key(5)
            con('logic on',.2)
            if edge==0: opt(3,2,1)
            key(4,3)
        opt(3,2,1); opt(3,1,1); key(4,3)
    log('source and edge back at the start (8 and 2 turns)')
finally:
    con('logic off'); out()
