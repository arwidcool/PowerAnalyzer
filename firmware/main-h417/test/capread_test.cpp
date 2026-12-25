/* capread_test: CapRead gives the DUT's current whole and in its own reading: no lag, no hold, noise of OUT+ kept out. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
#include "board/CapRead.h"
using namespace CapRead;
static double gauss(){ double s=0; for(int i=0;i<12;i++) s+=rand()/(double)RAND_MAX; return s-6; }
static int fails=0;
#define CK(c,...) do{ if(!(c)){ fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } }while(0)
int main(){
    for (int k = 0; k < 2000000; k++) {   /* charge over time, 1 nA to 2.1 A, 1 ms to 4 s, against 64 bits */
        const uint32_t us = 1000u + (uint32_t)(((uint64_t)rand() << 15 | rand()) % (k & 1 ? 100000u : 3990000u));
        const int64_t  na = (int64_t)(((uint64_t)rand() << 30 | (uint64_t)rand() << 15 | rand()) % 2100000000u) >> (rand() % 30), fc = (k & 2 ? -1 : 1) * (na * us + rand() % us);
        const int64_t  e  = (int64_t)CapRead::over(fc, us) - fc / (int64_t)us;
        if (e > 1 + na / 100000000 || e < -1 - na / 100000000) { printf("FAIL over(%lld, %u): off by %lld nA\n", (long long)fc, us, (long long)e); return 1; }
    }
  static Reader r; const int nf=44000; double worst=0;
  /* a load step of any size, anywhere in a reading: each reading is its own mean, to the noise of the edges */
  for(double load: {50.,1000.,300000.}) for(int at=0;at<100;at+=7){
    r={}; Mark a{},b{}; r.mark(a); double sum=0; int cnt=0; int rd=0; int32_t prev=5000000;
    Mark open=a; double truth[12]={0};
    for(int k=0;k<1200;k++){
      double i=k>=500+at?load:0; int32_t uv=5000000+(int32_t)lround(45*gauss()); int32_t full=(int32_t)((int64_t)(uv-prev)*nf/1000); prev=uv; if(k==0) full=0;
      r.step(uv,(int32_t)i,full,1000,false,false,nf); truth[k/100]+=i/100;
      if(k%100==4&&k>100){} 
      (void)sum;(void)cnt;(void)rd;(void)open;
    }
    /* again with marks at each 100 steps */
    r={}; prev=5000000; Mark m[13]={}; int next=1;
    for(int k=0;k<1200;k++){
      double i=k>=500+at?load:0; int32_t uv=5000000+(int32_t)lround(45*gauss()); int32_t full=k?(int32_t)((int64_t)(uv-prev)*nf/1000):0; prev=uv;
      r.step(uv,(int32_t)i,full,1000,false,false,nf);
      if((k+1)%100==0&&next<13) r.mark(m[next++]);
      for(int j=1;j<next;j++) r.ready(m[j]);
    }
    for(int j=1;j<11;j++){ CK(m[j].have&&m[j+1].have,"mark %d not ready",j); int32_t v=reading(m[j],m[j+1],(int32_t)lround(truth[j])); double e=v-truth[j]; if(fabs(e)>worst) worst=fabs(e); CK(fabs(e)<60+load*1e-3,"load %.0f at %d reading %d: %d for %.0f",load,at,j,v,truth[j]); }
  }
  printf("load steps: worst error %.1f nA in any 0.1 s reading\n",worst);
  /* a setpoint move: mA of charge, then readings from the good steps only; a reading full of it is none */
  r={}; int32_t prev=5000000; Mark m[8]={}; int next=1; const double dut=2000;
  for(int k=0;k<700;k++){
    int32_t v=k<250?5000000:k<290?5000000+(k-249)*100000:9000000; int32_t full=(int32_t)((int64_t)(v-prev)*nf/1000); prev=v;
    r.step(v,(int32_t)(dut+full*1.02),full,1000,k>=248&&k<400,false,nf);
    if((k+1)%100==0&&next<8) r.mark(m[next++]);
    for(int j=1;j<next;j++) r.ready(m[j]);
  }
  for(int j=1;j<6;j++){ int32_t v=reading(m[j],m[j+1],123456); if(j==2) CK(abs(v-2000)<30,"the reading with the move: %d",v); }
  /* at the floor all through a commanded move: none */
  r={}; Mark a{},b{}; for(int k=0;k<300;k++){ r.step(5000000-k*1000,-12500,-44000,1000,true,true,nf); if(k==50) r.mark(a); if(k==150) r.mark(b); r.ready(a); r.ready(b); }
  CK(a.have&&b.have&&reading(a,b,-12500)==kNone,"clipped reading is not none");
  /* a load that drags OUT+ without a setpoint move is never left out */
  r={}; prev=5000000; Mark p{},q{}; for(int k=0;k<300;k++){ int32_t v=5000000-(k>=100&&k<110?(k-99)*3000:k>=110?30000:0); int32_t f=(int32_t)((int64_t)(v-prev)*nf/1000); prev=v; r.step(v,(k>=100?500000:0)+f,f,1000,false,false,nf); if(k==49) r.mark(p); if(k==149) r.mark(q); r.ready(p); r.ready(q); }
  { double na=250000-44000.*30/100; int32_t v=reading(p,q,(int32_t)na); CK(abs(v-250000)<300,"load with a dip: %d",v); }
  printf("capread_test: %s\n",fails?"FAIL":"PASS"); return fails!=0; }
