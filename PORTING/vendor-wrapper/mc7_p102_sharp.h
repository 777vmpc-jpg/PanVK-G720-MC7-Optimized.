/* SPDX-License-Identifier: GPL-3.0-or-later
 * P102 (118.40.180): FC 27's picture, sharpened where it is enlarged.
 *
 * The pixel shader that ends the HDR picture (ab2b6579dacf38a0, its words in the 179
 * log) also enlarges it: one bilinear read of the scene, 1000x568 to 1712x960, for a
 * 1920x1080 image, and nothing that gives edges back. Here that one read becomes
 * five: the point and its neighbours one texel of the scene away. With y the square
 * root of a colour's luma,
 *   y' = clamp(y + s (y - mean of the four), least of the five, greatest of the five)
 * and the colour is scaled by (y'/y)^2: edges get steeper, the hue stays, and no
 * point gets brighter or darker (in luma) than what is around it, so no halos and no new
 * highlights. In the 178 videos' frames, reduced and enlarged again, it brings back
 * 4 to 11 % of the edges lost and comes nearer to the original in every one.
 * MC7_FC_SHARP=<percent>. 118.40.181: off unless asked for. The game draws at its own
 * size again, often the image's, where this only roughens the crowd.
 *
 * The patch: the shader must have exactly one read at an explicit level from a plain
 * 2D float texture, with nothing but the level; four more follow it with constant
 * offsets, which need no capability. Any other shape: no patch.
 */
#ifndef MC7_P102_SHARP_H
#define MC7_P102_SHARP_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
enum{P102_SHARP=0};
/* MC7_FC_SHARP: 1 to 200 percent; anything else off */
static inline uint32_t p102_strength(const char *s){
 if(!s||!*s)return P102_SHARP;
 char *end;const long v=strtol(s,&end,10);
 return *end||v<0?P102_SHARP:v>200?200u:(uint32_t)v;
}
/* The patched words (malloc'd), or NULL. */
static inline uint32_t *p102_sharp(const uint32_t *w,size_t n,uint32_t percent,size_t *on){
 if(!w||n<6||w[0]!=0x07230203u||!percent||percent>200)return NULL;
 const uint32_t bound=w[3];if(bound<2||bound>(1u<<22))return NULL;
 uint32_t *def=calloc(bound,4);if(!def)return NULL;    /* where each type and each load is, 0 none */
 uint32_t flt=0,vec=0,boolean=0,sint=0,iv2=0,ext=0;size_t fn=0,at=0;uint32_t *o=NULL;unsigned reads=0;
 for(size_t i=5;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;if(!len||len>n-i)goto done;
  const uint32_t *x=w+i;
  if(op==11&&len>=6&&!memcmp(x+2,"GLSL.std.450",13))ext=x[1];
  else if(op==22&&len==3&&x[2]==32)flt=x[1];
  else if(op==20&&len==2)boolean=x[1];
  else if(op==21&&len==4&&x[2]==32&&x[3]==1)sint=x[1];
  else if(op==23&&len==4&&flt&&x[2]==flt&&x[3]==4)vec=x[1];
  else if(op==23&&len==4&&sint&&x[2]==sint&&x[3]==2)iv2=x[1];
  if((op==25||op==27)&&len>=3&&x[1]<bound)def[x[1]]=(uint32_t)i;
  if(op==61&&len>=4&&x[2]<bound)def[x[2]]=(uint32_t)i;
  if(op==54&&!fn)fn=i;
  if(op==88&&len>=7&&vec&&x[1]==vec&&x[3]<bound&&def[x[3]]){
   const uint32_t *ld=w+def[x[3]],*si=ld[1]<bound&&def[ld[1]]?w+def[ld[1]]:NULL,*im=si&&(si[0]&0xffffu)==27&&si[2]<bound&&def[si[2]]?w+def[si[2]]:NULL;
   /* float, 2D, not arrayed, one sample, sampled */
   if(im&&(im[0]&0xffffu)==25&&(im[0]>>16)>=9&&im[2]==flt&&im[3]==1&&!im[5]&&!im[6]&&im[7]==1){reads++;at=len==7&&x[5]==2?i:0;}
  }
  i+=len;
 }
 if(!ext||!flt||!vec||!fn||reads!=1||!at)goto done;
 const size_t cap=n+640;    /* some 520 words are added */o=malloc(cap*4);if(!o)goto done;
 uint32_t id=bound;size_t k=fn;memcpy(o,w,fn*4);
#define P(...) do{const uint32_t x_[]={__VA_ARGS__};memcpy(o+k,x_,sizeof x_);k+=sizeof x_/4;}while(0)
 if(!boolean){boolean=id++;P(2u<<16|20u,boolean);}
 if(!sint){sint=id++;P(4u<<16|21u,sint,32,1);}
 if(!iv2){iv2=id++;P(4u<<16|23u,iv2,sint,2);}
 const float val[8]={0.2126f,0.7152f,0.0722f,0.25f,(float)percent/100.0f,0.0f,1e-4f,1.0f};uint32_t c[8],z[3],off[4];
 for(unsigned j=0;j<8;j++){uint32_t b;memcpy(&b,&val[j],4);c[j]=id++;P(4u<<16|43u,flt,c[j],b);}
 for(uint32_t j=0;j<3;j++){z[j]=id++;P(4u<<16|43u,sint,z[j],j-1u);}   /* -1, 0, 1 */
 static const uint8_t ox[4]={2,0,1,1},oy[4]={1,1,2,0};
 for(unsigned j=0;j<4;j++){off[j]=id++;P(5u<<16|44u,iv2,off[j],z[ox[j]],z[oy[j]]);}
 memcpy(o+k,w+fn,(at-fn)*4);k+=at-fn;
 const uint32_t *x=w+at;uint32_t s[5],y[5];
 s[0]=id++;P(x[0],x[1],s[0],x[3],x[4],x[5],x[6]);
 for(unsigned j=0;j<4;j++){s[j+1]=id++;P(8u<<16|88u,vec,s[j+1],x[3],x[4],10u,x[6],off[j]);}
 uint32_t r;
#define SET(v,call) do{r=id++;call;v=r;}while(0)
#define P2(v,op,a,b) SET(v,P(5u<<16|(op),flt,r,(a),(b)))
#define PX(v,f,a,b) SET(v,P(7u<<16|12u,flt,r,ext,(f),(a),(b)))
 for(unsigned j=0;j<5;j++){
  uint32_t e[3],m[3],t;
  for(uint32_t q=0;q<3;q++){e[q]=id++;P(5u<<16|81u,flt,e[q],s[j],q);P2(m[q],133u,e[q],c[q]);}
  P2(t,129u,m[0],m[1]);P2(t,129u,t,m[2]);PX(t,40u,t,c[5]);
  y[j]=id++;P(6u<<16|12u,flt,y[j],ext,31u,t);
 }
 uint32_t sum,d,lo=y[0],hi=y[0],a,b,ok;
 P2(sum,129u,y[1],y[2]);P2(sum,129u,sum,y[3]);P2(sum,129u,sum,y[4]);P2(sum,133u,sum,c[3]);
 P2(d,131u,y[0],sum);P2(d,133u,d,c[4]);P2(d,129u,y[0],d);
 for(unsigned j=1;j<5;j++){PX(a,37u,lo,y[j]);lo=a;PX(b,40u,hi,y[j]);hi=b;}
 PX(d,40u,d,lo);PX(d,37u,d,hi);
 P2(d,136u,d,y[0]);P2(d,133u,d,d);
 ok=id++;P(5u<<16|186u,boolean,ok,y[0],c[6]);                    /* false for black and for not a number: as read */
 a=id++;P(6u<<16|169u,flt,a,ok,d,c[7]);
 uint32_t v=id++;P(5u<<16|142u,vec,v,s[0],a);
 b=id++;P(5u<<16|81u,flt,b,s[0],3u);
 P(6u<<16|82u,vec,x[2],b,v,3u);                                  /* alpha as read; the original read's own name */
#undef PX
#undef P2
#undef SET
#undef P
 if(k+(n-at-7)>cap){free(o);o=NULL;goto done;}
 memcpy(o+k,w+at+7,(n-at-7)*4);k+=n-at-7;
 o[3]=id;*on=k;
done:
 free(def);return o;
}
#endif
