# fit weights (last 'weights' line of a capnl2 run) -> the integers of board/CreepLogic.h, nF x 16. Checked on the 16-record fit: gives the numbers flashed 12-22 04:04
import sys,math
TL=[.01,.03,.1,.4,2,10]; R=[1e-3*math.exp(-1e-3/t)/-math.expm1(-1e-3/t) for t in TL]   # the fit reads its lags after the 1 ms step
def conv(f):
    w=[float(x) for x in [l for l in open(f) if 'weights' in l][-1].split('weights')[1].split(',')]; g=[w[6*k:6*k+6] for k in range(5)]
    return [round(16*a*r) for a,r in zip(g[0],R)],[round(16*a*r) for a,r in zip(g[4],R)],*[[round(16*a) for a in g[k]] for k in (1,2,3)]
if __name__=='__main__':
    for n,v in zip(('kLinNf','kSqNf','k1Nf','k3Nf','kcNf'),conv(sys.argv[1])): print(n,'{'+', '.join(map(str,v))+'}')
