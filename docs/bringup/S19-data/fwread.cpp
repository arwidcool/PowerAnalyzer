// fwread pre.csv ms.csv table.txt gain_ppm offset out.csv : the firmware's model (CapLogic, CreepLogic) and its reader (CapRead) over the raw 1 ms means.
// Every 0.1 s reading of the run, moves included. out: t s, OUT+ V, s since the last move, stop, nA (nan = no reading), good ms, ms since move start
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#include "board/CapLogic.h"
#include "board/CapRead.h"
#include "board_config.h"
struct P{double v,z;};
int main(int c,char**a){
  std::vector<P> T; { FILE*f=fopen(a[3],"r"); double v,z; while(fscanf(f,"%lf %lf",&v,&z)==2) T.push_back({v,z}); fclose(f); }
  const double g=1+atof(a[4])*1e-6, of=atof(a[5]);
  // the INA bias jump at 3.29 V: between two points 45 uA apart the side is the nearer one, as Cal::zlJumpSee does
  // the INA bias jump: the side is remembered and changes as in Cal::zlJumpSeeIn, the held side follows its own line (CalMath::lineNa)
  size_t J=0; for(size_t k=1;k<T.size();k++) if(T[k].z-T[k-1].z>20000&&T[k].v-T[k-1].v<=20){ J=k; break; }
  bool hiS=false,refOk=false; double su=0,ref=0; int quiet=0;
  auto lin=[&](const P&p,const P&q,double mv){ return p.z+(q.z-p.z)*(mv-p.v)/(q.v-p.v); };
  auto zero=[&](double mv,double){ if(J>1&&J+1<T.size()){ double a0=T[J-1].v,a1=T[J].v; if(hiS&&mv<a1&&mv>=a0-CFG_CAL_ZL_BAND_DOWN_UV/1e3){ size_t h=J+1; while(h+1<T.size()&&T[h].v<a1+14) h++; return lin(T[J],T[h],mv); }
      if(!hiS&&mv>a0&&mv<a1+CFG_CAL_ZL_BAND_UP_UV/1e3){ size_t h=J-2; while(h>0&&T[h].v>a0-28) h--; return lin(T[h],T[J-1],mv); } if(mv>a0&&mv<a1) return hiS?T[J].z:T[J-1].z; }
    size_t k=1; while(k+1<T.size()&&T[k].v<mv) k++; return lin(T[k-1],T[k],mv); };
  auto see=[&](double na,double mv,bool low){ if(!J) return; double a0=T[J-1].v,a1=T[J].v,j=T[J].z-T[J-1].z,t=j/CFG_CAL_ZL_JUMP_TOL_DIV; su=su==0?mv:su+(mv-su)/(1<<CFG_CAL_ZL_UV_SMOOTH); if(!low||fabs(mv-su)>CFG_CAL_ZL_STILL_UV/1e3){ quiet=0; return; }
    if(quiet<(int)CFG_CAL_ZL_SETTLE_STEPS){ quiet++; return; } if(su>=a1+CFG_CAL_ZL_BAND_UP_UV/1e3||su+CFG_CAL_ZL_BAND_DOWN_UV/1e3<a0){ bool h=su>=a1; if(h!=hiS){ na+=h?-j:j; hiS=h; } ref=na; refOk=true; return; }
    if(refOk){ double d=na-ref; if(!hiS&&fabs(d-j)<t) hiS=true; else if(hiS&&fabs(d+j)<t) hiS=false; } };
  struct R{int32_t uv,na; bool have,floor; int gr;}; std::vector<R> r; { FILE*q=fopen(a[2],"r"); char l[512]; fgets(l,512,q); double pv=0;
    while(fgets(l,512,q)){ char*s=l; double x[7]; for(int i=0;i<7;i++){ char*e; x[i]=strtod(s,&e); if(e==s) x[i]=NAN; s=strchr(s,','); if(!s) break; s++; } double mv=isfinite(x[1])?x[1]:pv; pv=mv; bool h=isfinite(x[4]); double cal=h?x[4]*g+of:0;
      const bool lw=h&&(int)x[2]==0; const double nz=cal-(lw?zero(mv,cal):0); if(h) see(nz,mv,lw); else quiet=0; r.push_back({(int32_t)lround(mv*1000),h?(int32_t)lround(nz):0,h,lw&&x[5]<-12300,(int)x[2]}); } fclose(q); }
  const int N=(int)r.size(); CapLogic::Model m{}; static int16_t nf[CapLogic::kNf]={}; nf[2*CapLogic::kN]=4400; m.rest(r[0].uv);
  { FILE*p=fopen(a[1],"r"); double x; bool f=true; while(p&&fscanf(p,"%lf",&x)==1){ int32_t u=(int32_t)lround(x*1e6); if(f) m.cr.rest(u); f=false; m.cr.step(u,100000u);} if(p) fclose(p); }
  std::vector<double> cs(N+1,0); for(int i=0;i<N;i++) cs[i+1]=cs[i]+r[i].uv; auto sm=[&](int i){int p=i<4?0:i-4,q=i+5>N?N:i+5;return (cs[q]-cs[p])/(q-p);};
  std::vector<char> mv(N); for(int i=0;i<N;i++) mv[i]=fabs(sm(i)-sm(i<6?0:i-6))>1200;
  static CapRead::Reader rd; CapRead::Mark A{},B{}; FILE*o=fopen(a[6],"w"); int stop=0,since=100000,start=100000; double sum=0; int cnt=0; struct W{CapRead::Mark a,b; double na; int e,since,start,stop;}; std::vector<W> q; bool have=false;
  uint32_t cmd=10000000;
  for(int i=0;i<N;i++){
    const R&x=r[i]; bool src=x.uv>50000; if(mv[i]){ if(since>12){ start=0; stop++; } since=0; cmd=0; } else { since++; cmd+=1000; } start++;
    m.step(nf,x.uv,1000u,src,mv[i]!=0,CFG_CAP_STILL_UV,CFG_CAP_TAIL_US,0);
    if(x.have){ rd.step(x.uv,x.na,m.full,1000u,cmd<CFG_CAP_CMD_US,x.floor,CapLogic::g_stillNf); sum+=x.na; cnt++; }
    for(W&w:q){ rd.ready(w.a); rd.ready(w.b); } if(have) rd.ready(A);
    while(!q.empty()&&q[0].a.have&&q[0].b.have){ W&w=q[0]; int32_t v=CapRead::reading(w.a,w.b,(int32_t)lround(w.na)); if(r[w.e].uv>30000) fprintf(o,"%.1f,%.4f,%.3f,%d,%s%.0f,%u,%d\n",w.e/1e3,r[w.e].uv/1e6,w.since/1e3,w.stop,v==CapRead::kNone?"nan":"",v==CapRead::kNone?0.:(double)v,(w.b.tGood-w.a.tGood)/1000,w.start); q.erase(q.begin()); }
    if((i+1)%100==0){ if(have&&cnt){ rd.mark(B); q.push_back({A,B,sum/cnt,i,since,start,stop}); } rd.mark(A); have=true; rd.ready(A); sum=0; cnt=0; }
  }
  fclose(o); return 0; }
