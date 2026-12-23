/* SPDX-License-Identifier: GPL-3.0-or-later
 * P101 (118.40.179): the strongest whites of FC 27's picture, held back.
 *
 * The 178 videos: the pitch view sits where it should (a mean of 104 of 255, 0.4 %
 * of the picture at 235 or more), replays and close shots have 5 to 21 % there: sky,
 * white shirts, posts, the net, advertising boards. Exposure alone (P97 dim) moves
 * the whole picture and did not cure them. This is a shoulder at the end of the
 * pixel shader that turns the HDR frame into the 8-bit one (ab2b6579dacf38a0 in the
 * pack; text and panels are drawn after it): a colour whose luma l is above the
 * knee k is scaled to luma k + d/(1+A d), d = l-k, so that l = 1 comes out at `top`.
 * The curve starts with slope 1, keeps the hue, and leaves everything below the
 * knee, so the grass of the pitch view, exactly as it was. Written into the private
 * library (mc7_p95_dual_all.h). 118.40.180: 179 bent from 55 % and ended at 80 %,
 * still too white for the user: now 45 % and 72 %. MC7_FC_HILIGHT=<top in percent>, 0 or 100 off.
 *
 * The patch: before each return of the entry function, the colour written to output
 * 0 is loaded, scaled and stored again. Only plain operations, no new capability.
 * Another shape than one 32-bit vec4 at location 0: no patch.
 */
#ifndef MC7_P101_TONE_H
#define MC7_P101_TONE_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define P101_KEY_TONE UINT64_C(0xab2b6579dacf38a0)
enum{P101_KNEE=45,P101_TOP=72};   /* percent */
/* MC7_FC_HILIGHT: 50 to 99; 0 or 100 off (0 returned); anything else the default */
static inline uint32_t p101_top(const char *s){
 if(!s||!*s)return P101_TOP;
 char *end;const long v=strtol(s,&end,10);
 if(*end||v<0)return P101_TOP;
 return !v||v>=100?0u:v<50?50u:(uint32_t)v;
}
/* the curve itself, for the tests: luma in, luma out */
static inline float p101_a(uint32_t top){const float r=1.0f-P101_KNEE/100.0f;return (r/(top/100.0f-P101_KNEE/100.0f)-1.0f)/r;}
static inline float p101_curve(float l,uint32_t top){const float d=l-P101_KNEE/100.0f;return d>0?P101_KNEE/100.0f+d/(1.0f+p101_a(top)*d):l;}
/* The patched words (malloc'd), or NULL. */
static inline uint32_t *p101_tone(const uint32_t *w,size_t n,uint32_t top,size_t *on){
 if(!w||n<6||w[0]!=0x07230203u||top<50||top>99)return NULL;
 const uint32_t bound=w[3];if(bound<2||bound>(1u<<22))return NULL;
 uint32_t entry=0,flt=0,vec=0,boolean=0,ptr=0,var=0,nloc=0,returns=0;size_t fn=0;bool in=false;
 for(size_t i=5;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;if(!len||len>n-i)return NULL;
  if(op==15&&len>=4){if(w[i+1]!=4||entry)return NULL;entry=w[i+2];}   /* one entry point, a pixel shader */
  else if(op==22&&len==3&&w[i+2]==32)flt=w[i+1];
  else if(op==20&&len==2)boolean=w[i+1];
  else if(op==23&&len==4&&flt&&w[i+2]==flt&&w[i+3]==4)vec=w[i+1];
  else if(op==32&&len==4&&w[i+2]==3&&vec&&w[i+3]==vec&&!ptr)ptr=w[i+1];
  else if(op==54&&len==5){if(!fn)fn=i;in=w[i+2]==entry;}
  else if(op==56)in=false;
  else if(op==253&&in)returns++;
  i+=len;
 }
 if(!entry||!flt||!vec||!ptr||!fn||!returns)return NULL;
 /* the output at location 0, with no component or index of its own */
 for(size_t i=5;i<fn;i+=w[i]>>16)if((w[i]&0xffffu)==59&&(w[i]>>16)>=4&&w[i+3]==3&&w[i+1]==ptr){
  bool zero=false,odd=false;
  for(size_t j=5;j<fn;j+=w[j]>>16)if((w[j]&0xffffu)==71&&(w[j]>>16)>=3&&w[j+1]==w[i+2]){
   if(w[j+2]==30)zero=(w[j]>>16)==4&&w[j+3]==0;
   if(w[j+2]==31||(w[j+2]==32&&(w[j]>>16)==4&&w[j+3]))odd=true;
  }
  if(zero){nloc++;if(odd)return NULL;var=w[i+2];}
 }
 if(nloc!=1)return NULL;
 const size_t cap=n+2+7*4+(size_t)returns*115;   /* 115 words before each return */uint32_t *o=malloc(cap*4);if(!o)return NULL;
 uint32_t id=bound;size_t k=fn;memcpy(o,w,fn*4);
#define P(...) do{const uint32_t x_[]={__VA_ARGS__};memcpy(o+k,x_,sizeof x_);k+=sizeof x_/4;}while(0)
 const bool added=!boolean;
 if(added){boolean=id++;P(2u<<16|20u,boolean);}
 const float val[7]={0.2126f,0.7152f,0.0722f,P101_KNEE/100.0f,p101_a(top),1.0f,0.0f};uint32_t c[7];
 for(unsigned j=0;j<7;j++){uint32_t b;memcpy(&b,&val[j],4);c[j]=id++;P(4u<<16|43u,flt,c[j],b);}
 in=false;
 for(size_t i=fn;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;
  if(op==54)in=w[i+2]==entry;
  else if(op==56)in=false;
  else if(op==253&&in){
   const uint32_t t=id;id+=22;
   P(4u<<16|61u,vec,t,var);                                                       /* the colour */
   for(uint32_t j=0;j<4;j++)P(5u<<16|81u,flt,t+1+j,t,j);
   for(uint32_t j=0;j<3;j++)P(5u<<16|133u,flt,t+5+j,t+1+j,c[j]);
   P(5u<<16|129u,flt,t+8,t+5,t+6);P(5u<<16|129u,flt,t+9,t+8,t+7);                 /* l */
   P(5u<<16|131u,flt,t+10,t+9,c[3]);                                              /* d = l-k */
   P(5u<<16|186u,boolean,t+11,t+10,c[6]);                                         /* d > 0: false for not a number */
   P(5u<<16|133u,flt,t+12,t+10,c[4]);P(5u<<16|129u,flt,t+13,t+12,c[5]);           /* 1+A d */
   P(5u<<16|136u,flt,t+14,t+10,t+13);P(5u<<16|129u,flt,t+15,t+14,c[3]);           /* k+d/(1+A d) */
   P(5u<<16|136u,flt,t+16,t+15,t+9);P(6u<<16|169u,flt,t+17,t+11,t+16,c[5]);       /* over l, or 1 */
   for(uint32_t j=0;j<3;j++)P(5u<<16|133u,flt,t+18+j,t+1+j,t+17);
   P(7u<<16|80u,vec,t+21,t+18,t+19,t+20,t+4);P(3u<<16|62u,var,t+21);
  }
  memcpy(o+k,w+i,(size_t)len*4);k+=len;i+=len;
 }
#undef P
 if(k!=cap-(added?0u:2u)){free(o);return NULL;}
 o[3]=id;*on=k;return o;
}
#endif
