/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P175: test_p175 <test_p175.spvasm's words> <out>. The shader before and after, worked out for every pair of shadows; what is not the pitch stays. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "mc7_p175_shadow_dark.h"
static float V[4096][4];
static void run(const uint32_t *w,size_t n,const float in[4],float out[3]){   /* the few instructions the test's shader has, no branches */
 uint32_t input=0,output=0;memset(V,0,sizeof V);assert(w[3]<4096);
 for(size_t i=5;i<n;i+=w[i]>>16){const uint32_t *q=w+i,op=q[0]&65535;float *r=op==12||op>=43?(q[0]>>16)>2&&q[2]<4096?V[q[2]]:V[0]:V[0];
  #define A V[q[3]][0]
  #define B V[q[4]][0]
  if(op==43)memcpy(r,q+3,4);else if(op==59){if(q[3]==1)input=q[2];if(q[3]==3)output=q[2];}
  else if(op==61){if(q[3]==input)memcpy(r,in,16);else memcpy(r,V[q[3]],16);}else if(op==62)memcpy(V[q[1]],V[q[2]],16);
  else if(op==81)r[0]=V[q[3]][q[4]];else if(op==80)for(uint32_t k=0;k+3<q[0]>>16;k++)r[k]=V[q[3+k]][0];
  else if(op==127)r[0]=-A;else if(op==129)r[0]=A+B;else if(op==131)r[0]=A-B;else if(op==133)r[0]=A*B;
  else if(op==12){const float x=V[q[5]][0],y=V[q[6]][0];if(q[4]==79)r[0]=fminf(x,y);else if(q[4]==81)r[0]=fminf(fmaxf(x,y),V[q[7]][0]);else{assert(q[4]==50);r[0]=fmaf(x,y,V[q[7]][0]);}}}
 memcpy(out,V[output],12);
}
static uint32_t *one(const uint32_t *w,size_t n,uint32_t op,uint32_t at,uint32_t was,uint32_t to){   /* a copy with one word of one instruction changed */
 uint32_t *c=malloc(n*4);assert(c);memcpy(c,w,n*4);unsigned k=0;for(size_t i=5;i<n;i+=w[i]>>16)if((w[i]&65535)==op&&at<w[i]>>16&&w[i+at]==was&&!k++)c[i+at]=to;
 assert(k);return c;}
int main(int c,char **v){
 assert(c==3&&p175_percent(NULL)==50&&p175_percent("")==50&&!p175_percent("0")&&p175_percent("30")==30&&p175_percent("99")==90&&p175_percent("x")==50&&p175_percent("-4")==50);
 FILE *f=fopen(v[1],"rb");assert(f);fseek(f,0,SEEK_END);const size_t n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(n*4);assert(w&&fread(w,4,n,f)==n);fclose(f);
 size_t on=0;
 for(uint32_t k=10;k<=90;k+=20){uint32_t *o=p175_dark(w,n,k,&on);assert(o&&on>n);
  if(k==50){f=fopen(v[2],"wb");assert(f&&fwrite(o,4,on,f)==on);fclose(f);}
  for(int d=0;d<=16;d++)for(int s=0;s<=16;s++)for(int a=0;a<3;a++){const float in[4]={(float)d/16,(float)s/16,.7f,(float)a*.3f};float x[3],y[3];run(w,n,in,x);run(o,on,in,y);
   const float t=s>d?(float)(s-d)/16:0,want=1-(float)k/100*t*(2-t);
   for(int j=0;j<3;j++){assert(x[j]>0);if(s<=d)assert(x[j]==y[j]);else assert(fabsf(y[j]/x[j]-want)<1e-5f);}}   /* lit, or in the stadium's shade: bit by bit as it was */
  free(o);o=p175_dark(w,n,50,&on);free(o);}
 assert(!p175_dark(w,n,0,&on)&&!p175_dark(w,n,91,&on)&&!p175_dark(NULL,0,50,&on));
 for(size_t k=0;k<n;k++){uint32_t *x=malloc(k*4+4);memcpy(x,w,k*4);free(p175_dark(x,k,50,&on));free(x);}   /* never past the end */
 uint32_t *x;
 x=one(w,n,15,1,4,0);assert(!p175_dark(x,n,50,&on));free(x);                    /* not a pixel shader */
 x=one(w,n,43,3,0x42200000u,0x42280000u);assert(!p175_dark(x,n,50,&on));free(x);  /* another tiling: not the pitch */
 x=one(w,n,12,4,79,37);assert(!p175_dark(x,n,50,&on));free(x);                   /* no lesser of the two maps */
 puts("P175 PASS");free(w);return 0;}
