# mkuser.py : the acceptance runs, what a user does with the voltage. Never used in a fit. stepsA1 typed, A2 slider, A3 steps and squares, A4 output off and on
import random
def run(name,seed,body):
    r=random.Random(seed); L=['0.1 scpi OUTP OFF','0.3 scpi CURR 0.1']; t=[0.5]
    def v(x): L.append('%.3f scpi VOLT %.3f'%(t[0],min(15,max(0,x))))
    def c(s): L.append('%.3f scpi %s'%(t[0],s))
    def w(s): t[0]+=s
    body(r,v,c,w,t); L.append('%.2f scpi VOLT 0'%t[0]); open(name,'w',newline='\n').write('\n'.join(L)+'\n'); print(name,len(L),'lines','%.0f s'%t[0]); assert t[0]<290
def slide(r,v,w,a,b,s):   # a hand on the slider: 25 moves a second, not even
    n=max(2,int(s*25))
    for k in range(1,n+1):
        x=k/n; x=x*x*(3-2*x); v(a+(b-a)*x+r.uniform(-.004,.004)*abs(b-a)*(k<n)); w(.04)
def a1(r,v,c,w,t):
    v(3.3); w(1.5); c('OUTP ON'); w(5)
    q=[.05,.1,.2,.3,.5,.75,1,1.2,1.5,1.8,2,2.5,3,3.3,3.6,4.2,5,6,7.5,9,10,12,13.5,15]+[round(r.uniform(.05,15),3) for _ in range(12)]; r.shuffle(q)
    for x in q: v(x); w(r.choice([2,4,6,9,12]))
def a2(r,v,c,w,t):
    p=5.0; v(p); w(1.5); c('OUTP ON'); w(5)
    while t[0]<270:
        q=r.choice([r.uniform(.05,1),r.uniform(1,5),r.uniform(5,15)]); slide(r,v,w,p,q,r.choice([.2,.5,1,2.5])); p=q
        if r.random()<.35: q=max(.05,min(15,p+r.uniform(-.5,.5))); slide(r,v,w,p,q,.4); p=q   # overshoots by hand and comes back
        w(r.choice([.4,1,3,6,9]))
def a3(r,v,c,w,t):
    v(0.5); w(1.5); c('OUTP ON'); w(4)
    for x in list(range(1,16))+list(range(14,0,-1)): v(x); w(2)
    for x in [1+.1*k for k in range(1,11)]+[2-.1*k for k in range(1,11)]: v(x); w(1)
    for b in (5,12): 
        for k in list(range(1,6))+[4,3,2,1,0]: v(b+.01*k); w(1)
        for k in (1,2,3,2,1,0): v(b+.001*k); w(1)
    for lo,hi,h,n in ((1,5,1,8),(0.1,15,2,6),(3.3,1.8,.5,12),(5,9,.25,16)):
        for k in range(n): v(hi if k%2==0 else lo); w(h)
        w(6)
def a4(r,v,c,w,t):
    v(5); w(1.5); c('OUTP ON'); w(6)
    for x,y,off in ((5,5,2),(12,12,3),(12,2,3),(2,15,5),(15,.3,4),(.3,3.3,2),(3.3,1,10),(1,9,1)):
        v(x); w(8); c('OUTP OFF'); w(off/2); v(y); w(off/2); c('OUTP ON'); w(9)
    v(0); w(4); v(5); w(8); v(0); w(2); v(.2); w(8)
    v(7); w(35)
for n,s,b in (('stepsA1.txt',71001,a1),('stepsA2.txt',71002,a2),('stepsA3.txt',71003,a3),('stepsA4.txt',71004,a4)): run(n,s,b)
