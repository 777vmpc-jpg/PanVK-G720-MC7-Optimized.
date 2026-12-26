/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P148: the words of a small shader with the game's shape before and after; what is not that shape stays. Given shader files, the patched ones are written beside a second argument. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "mc7_p148_shadow_edge.h"
#define I(op,len) ((uint32_t)(len)<<16|(op))
static uint32_t W[256];static size_t N;
static void put(unsigned c,const uint32_t *v){memcpy(W+N,v,c*4u);N+=c;}
#define P(...) do{const uint32_t v_[]={__VA_ARGS__};put(sizeof v_/4,v_);}while(0)
/* 1 the ext import, 2 main, 3 float, 4 1/15, 5 zero, 6 one, 7 x, 8 product, 9 clamp */
static void make(uint32_t model,uint32_t factor,bool gather,uint32_t clamp,uint32_t hi,bool again,bool turned){
 N=0;P(0x07230203u,0x10300u,0,20u,0);P(I(17,2),1u);{uint32_t v[6]={I(11,6),1u};memcpy(v+2,"GLSL.std.450",13);put(6,v);}
 P(I(14,3),0,1u);P(I(15,5),model,2u,0x6e69616du,0);P(I(22,3),3u,32u);P(I(43,4),3u,4u,factor);P(I(43,4),3u,5u,0);P(I(43,4),3u,6u,0x3f800000u);P(I(43,4),3u,7u,0x41200000u);
 if(gather)P(I(97,6),3u,10u,11u,12u,13u);
 if(turned)P(I(133,5),3u,8u,4u,7u);else P(I(133,5),3u,8u,7u,4u);
 P(I(12,8),3u,9u,1u,clamp,8u,5u,hi);if(again)P(I(129,5),3u,14u,8u,9u);P(I(253,1));
}
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);const long l=ftell(f);rewind(f);uint32_t *w=malloc((size_t)l);assert(w&&fread(w,1,(size_t)l,f)==(size_t)l);fclose(f);*n=(size_t)l/4;return w;}
int main(int c,char **v){
 size_t on=0;unsigned k=0;
 assert(p148_percent(NULL)==170&&p148_percent("")==170&&!p148_percent("0")&&!p148_percent("100")&&p148_percent("250")==250&&p148_percent("999")==300&&p148_percent("x")==170&&p148_percent("-3")==170);
 for(int t=0;t<2;t++)for(uint32_t cl=43;cl<=81;cl+=38){
  make(4,0x3d888889u,true,cl,6,false,t);uint32_t *o=p148_edge(W,N,170,&on,&k);assert(o&&k==1&&on==N+11&&o[3]==22);
  size_t i=5,seen=0;for(;i<on;i+=o[i]>>16){assert(o[i]>>16);if((o[i]&65535u)==12&&o[i+4]==50){float a=0,b=0;assert(o[i+1]==3&&o[i+2]==8&&o[i+3]==1&&o[i+5]==7&&o[i+6]==20&&o[i+7]==21);
    for(size_t j=5;j<on;j+=o[j]>>16)if((o[j]&65535u)==43){if(o[j+2]==20)memcpy(&a,o+j+3,4);if(o[j+2]==21)memcpy(&b,o+j+3,4);}
    assert(fabsf(15*a+b-1.35f)<1e-5f&&fabsf(7.5f*a+b-.5f)<1e-6f&&fabsf(b+.35f)<1e-6f);seen++;}assert((o[i]&65535u)!=133);}
  assert(i==on&&seen==1);free(o);}
 make(4,0x3d888889u,true,81,6,false,false);assert(!p148_edge(W,N,100,&on,&k)&&!p148_edge(W,N,301,&on,&k)&&!p148_edge(W,N-3,170,&on,&k)&&!p148_edge(W,4,170,&on,&k)&&!p148_edge(NULL,0,170,&on,&k));
 make(4,0x3c864b8au,true,81,6,false,false);{uint32_t *o=p148_edge(W,N,140,&on,&k);float a=0;assert(o&&k==1);for(size_t j=5;j<on;j+=o[j]>>16)if((o[j]&65535u)==43&&o[j+2]==20)memcpy(&a,o+j+3,4);assert(fabsf(61*a-1.4f)<1e-5f);free(o);}   /* the mask's */
 make(0,0x3d888889u,true,81,6,false,false);assert(!p148_edge(W,N,170,&on,&k));   /* not a pixel shader */
 make(4,0x3d88888au,true,81,6,false,false);assert(!p148_edge(W,N,170,&on,&k));   /* not 1/15 */
 make(4,0x3d888889u,false,81,6,false,false);assert(!p148_edge(W,N,170,&on,&k));  /* no shadow map */
 make(4,0x3d888889u,true,80,6,false,false);assert(!p148_edge(W,N,170,&on,&k));   /* no clamp */
 make(4,0x3d888889u,true,81,7,false,false);assert(!p148_edge(W,N,170,&on,&k));   /* not to one */
 make(4,0x3d888889u,true,81,6,true,false);assert(!p148_edge(W,N,170,&on,&k));    /* the sum used elsewhere */
 unsigned with=0,all=0;
 for(int i=2;i<c;i++){size_t n;uint32_t *w=load(v[i],&n),*o=p148_edge(w,n,170,&on,&k);if(o){char p[700];const char *b=strrchr(v[i],'/');snprintf(p,sizeof p,"%s/%s",v[1],b?b+1:v[i]);FILE *f=fopen(p,"wb");assert(f&&fwrite(o,4,on,f)==on);fclose(f);assert(on==n+8+3*k);with++;all+=k;free(o);}free(w);}
 if(c>2)printf("P148: %u of %d shaders, %u sums\n",with,c-2,all);
 puts("P148 PASS");return 0;
}
