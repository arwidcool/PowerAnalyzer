#include "board/CapLogic.h"
inline void mark(uint32_t id,uint32_t v){register uint32_t a0 asm("a0")=id;register uint32_t a1 asm("a1")=v;register uint32_t a7 asm("a7")=2;asm volatile("ecall"::"r"(a0),"r"(a1),"r"(a7):"memory");}
extern "C"{void*memcpy(void*d,const void*s,size_t n){auto*o=(uint8_t*)d;auto*i=(const uint8_t*)s;while(n--)*o++=*i++;return d;}void*memset(void*d,int c,size_t n){auto*o=(uint8_t*)d;while(n--)*o++=(uint8_t)c;return d;}}
static uint32_t cyc(){uint32_t c;asm volatile("csrr %0, cycle":"=r"(c));return c;}
static CapLogic::Model m; volatile int32_t sink;
int main(const uint8_t*,uint32_t){static const int16_t nf[17]={417,1551,414,-677,554,620,453,405,850,667,60,25,680,474,330,330,4650};
 m.rest(1000000);uint32_t w=0,wc=0;for(int i=0;i<400;i++){int32_t uv=i<100?1000000+i%7*40:i<200?14000000+i%7*40:300000;uint32_t a=cyc();m.step(nf,uv,1000u+i%40,true,false,3000,200000u,60);uint32_t b=cyc();if(b-a>w)w=b-a;
  a=cyc();sink=(int32_t)m.cr.step(uv,1000u+i%40);b=cyc();if(b-a>wc)wc=b-a;}mark(1,w);mark(1,wc);return 0;}
extern "C" __attribute__((section(".text.start"), naked)) void _start()
{
    asm volatile(
        "la t0, __bss_start\n la t1, __bss_end\n1: bgeu t0, t1, 2f\n sw zero, 0(t0)\n addi t0, t0, 4\n j 1b\n2:\n"
        "mv s0, a0\n mv s1, a1\n"
        "la s2, __init_start\n la s3, __init_end\n3: bgeu s2, s3, 4f\n lw t0, 0(s2)\n jalr t0\n addi s2, s2, 4\n j 3b\n4:\n"
        "mv a0, s0\n mv a1, s1\n call main\n li a7, 1\n ecall\n");
}
extern "C" {
uint64_t __lshrdi3(uint64_t v,int n){uint32_t l=(uint32_t)v,h=(uint32_t)(v>>32);if(n==0)return v;if(n>=32)return h>>(n-32);return ((uint64_t)(h>>n)<<32)|((l>>n)|(h<<(32-n)));}
uint64_t __ashldi3(uint64_t v,int n){uint32_t l=(uint32_t)v,h=(uint32_t)(v>>32);if(n==0)return v;if(n>=32)return (uint64_t)(l<<(n-32))<<32;return ((uint64_t)((h<<n)|(l>>(32-n)))<<32)|(l<<n);}
uint32_t __udivsi3(uint32_t a,uint32_t b){uint32_t q=0,r=0;for(int i=31;i>=0;i--){r=(r<<1)|((a>>i)&1u);q<<=1;if(r>=b){r-=b;q|=1u;}}return q;}
uint32_t __umodsi3(uint32_t a,uint32_t b){return a-__udivsi3(a,b)*b;}
int32_t __divsi3(int32_t a,int32_t b){uint32_t q=__udivsi3(a<0?0u-(uint32_t)a:(uint32_t)a,b<0?0u-(uint32_t)b:(uint32_t)b);return (a<0)!=(b<0)?-(int32_t)q:(int32_t)q;}
}
extern "C" {
int32_t __modsi3(int32_t a,int32_t b){return a-__divsi3(a,b)*b;}
int64_t __divdi3(int64_t a,int64_t b){bool n=(a<0)!=(b<0);uint64_t x=a<0?0-(uint64_t)a:(uint64_t)a,y=b<0?0-(uint64_t)b:(uint64_t)b,q=0,r=0;for(int i=0;i<64;i++){r=(r<<1)|(x>>63);x<<=1;q<<=1;if(r>=y){r-=y;q|=1u;}}return n?-(int64_t)q:(int64_t)q;}
}
