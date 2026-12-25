exec(open('fitv2.py').read().split("a=lambda q,B")[0])
a=lambda q,B:B*q[:,None]; W=.05
A,R=model([Bv,a(up,Bv),a(dn,Bw),a(lowI,Bw),a(up**2,Bw)],[.3,W,W,.3,W])
p=np.linalg.lstsq(np.vstack([A,R]),np.concatenate([D[:,3],np.zeros(len(R))]),rcond=None)[0]
def f(raw,i):
    raw=np.asarray(raw,float); i=np.asarray(i,float); x=np.clip(raw*S,.7,15.1); U=np.maximum(raw-i,0)/65536; N=np.maximum(i-raw,0)/65536; L=np.exp(-np.maximum(i-1300,0)/3000.)
    b=hat(x,u); g=hat(x,kw); return np.hstack([b,a(U,b),a(N,g),a(L,g),a(U**2,g)])@p
vr=np.concatenate([np.arange(0,49153,8192),np.arange(50176,65537,1024)]); ic=np.arange(0,49153,4096)
T=np.array([[f([v],[i])[0] for i in ic] for v in vr]); Q=np.round(T*8).astype(int)
def look(v,i):
    v=int(round(v)); i=int(round(i)); i=min(max(i,0),49151)
    k,q=(v>>13,v&8191) if v<49152 else (6+((v-49152)>>10),((v-49152)&1023)<<3); k=min(k,len(vr)-2); j=i>>12; r=i&4095
    t0=Q[k,j]*4096+(Q[k,j+1]-Q[k,j])*r; t1=Q[k+1,j]*4096+(Q[k+1,j+1]-Q[k+1,j])*r; return (t0+((t1-t0)>>13)*q)/32768
e=np.array([(d[3]-look(d[2],d[1]))*S*1e3 for d in D]); print('table',Q.shape,Q.size*2,'B, range',Q.min(),Q.max(),' left rms %.2f worst %.2f mV'%(e.std(),abs(e).max()))
for t in range(0,len(D)):
    if abs(e[t])>1.2: print('  ',D[t,0],'V I',round(D[t,1]),round(e[t],2))
open('ChannelCarryTab.h','w',newline='\n').write('''/*
 * board/ChannelCarryTab.h - what to add to a voltage sample in the five-slot order, 1/8 code. Rows: its code, every 8192 to
 * 49152 (12.2 V), then every 1024, the OUT+ input settles differently from 13 V up. Columns: the current code before
 * it, every 4096. Against the slow ADC, 87 points, 1 to 15 V, 0 to 45 mA [V] 26.584. Made by tools/carry/fitv4.py.
 */
#pragma once

#include <stdint.h>

namespace ChannelCarry {

constexpr uint32_t kRows = %du, kCols = %du;
inline constexpr int16_t kVolt[kRows][kCols] = {
%s
};

}  // namespace ChannelCarry
'''%(Q.shape[0],Q.shape[1],'\n'.join('    {'+', '.join(map(str,r))+'},' for r in Q)))
