/* SPDX-License-Identifier: GPL-3.0-or-later
 * P127 (118.40.202): a sky at white keeps its blue and its gradient.
 *
 * FC 27's last full-screen passes put the scene's light through the game's own table, which ends at white. By day the sky is several times over it: in the 201
 * video it comes up blue out of the opening fade (red, green, blue 0.19, 0.49, 1 at the top, 0.40, 0.74, 1 above the stands) and is one flat 202, 221, 224 once
 * the light is up. The same in every recording since 173: the colour is in the picture the table reads and not in what it gives.
 *
 * After the table, before the interface is laid over it: where the result is near white, and has lost its colour, and the light that went in is led by blue as a
 * sky is (blue over green over red, red a fifth to a half below blue), MIX of the way to that light's own colour, as bright in blue as before. Shirts, lines, boards,
 * cloud and floodlights have no such lead; blue seats and boards still have their colour. All of it by smooth steps.
 *
 * Used for exactly the reviewed modules (p112_pics; their words are hashed), only after the validator accepts the result. MC7_FC_SKY=0: as the game has it. */
#ifndef MC7_P127_SKY_H
#define MC7_P127_SKY_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_p112_picture.h"
#define P127_MIX 0.6f
static __attribute__((unused)) bool p127_on;   /* set once, before the library is built */
/* The module with it (malloc'd), or NULL and why. bind: the binding of the game's constants (c3[4].x is the light the scene is multiplied by). */
static inline uint32_t *p127_sky(const uint32_t *w,size_t n,uint32_t bind,size_t *on,const char **why){
 *why="not a module";
 if(!w||n<5||w[0]!=0x07230203u||w[3]>1u<<20)return NULL;
 const uint32_t bound=w[3];uint8_t *dec=calloc(bound,1);int32_t *val=calloc(bound,4);uint32_t *o=NULL;
 if(!dec||!val){*why="no memory";goto done;}
 uint32_t ext=0,tf=0,ti=0,tu=0,c3=0,pl=0,ll=0,in[3]={0},ni=0,img=0,smp=0,lut=0,res=0,vec=0,got=0,open=0,out[3]={0};size_t fn=0,cut=0,next=0,at[3]={0};   /* the three one after the other: nothing between them reads one */
 for(size_t i=5;i<n;i+=w[i]>>16){
  const uint32_t op=w[i]&0xffffu,len=w[i]>>16,*a=w+i+1;
  if(!len||i+len>n){*why="cut short";goto done;}
#define P127_IN(k) (len>(k)&&a[(k)-1]<bound)
  switch(op){
  case 11:if(P127_IN(1)&&len==6&&!memcmp(a+1,"GLSL.std.450",13))ext=a[0];break;
  case 21:if(len==4&&a[1]==32){if(a[2])ti=a[0];else tu=a[0];}break;
  case 22:if(len==3&&a[1]==32)tf=a[0];break;
  case 25:if(len==9&&a[2]==2)img=a[0];break;                                                             /* OpTypeImage, 3D */
  case 27:if(len==3&&img&&a[1]==img)smp=a[0];break;
  case 43:if(len==4&&P127_IN(2)&&(a[0]==ti||a[0]==tu)&&a[2]<1u<<20)val[a[1]]=(int32_t)a[2]+1;break;
  case 71:if(len==4&&P127_IN(1)&&a[1]==33&&a[2]==bind)dec[a[0]]|=2;break;
  case 59:if(P127_IN(2)&&a[2]==2&&(dec[a[1]]&2))c3=a[1];break;
  case 54:if(fn){*why="more than one function";goto done;}fn=i;break;
  case 245:case 246:*why=op==245?"a phi":"a loop";goto done;
  case 247:open++;break;
  case 248:if(P127_IN(1)&&(dec[a[0]]&4))open--;break;
  case 65:if(len==7&&c3&&a[2]==c3&&a[3]<bound&&a[4]<bound&&a[5]<bound&&val[a[3]]==1&&val[a[4]]==5&&val[a[5]]==1)pl=a[1];break;   /* c3[4].x */
  case 61:if(pl&&a[2]==pl)ll=a[1];if(smp&&a[0]==smp){if(lut){*why="more than one table";goto done;}lut=a[1];}break;
  case 133:if(len==5&&ll&&!res&&(a[3]==ll||a[2]==ll)){if(ni==3||open){*why=open?"the light inside a branch":"another use of the light";goto done;}in[ni++]=a[1];}break;
  case 88:if(lut&&len>4&&a[2]==lut){if(res){*why="the table read twice";goto done;}res=a[1];}break;       /* OpImageSampleExplicitLod */
  case 79:if(res&&len==8&&a[2]==res&&a[3]==res){if(vec||a[4]||a[5]!=1||a[6]!=2){*why="the table's colour otherwise";goto done;}vec=a[1];}break;
  case 81:if(vec&&len==5&&a[2]==vec){if(a[3]>2||(got>>a[3]&1)||cut||open||a[0]!=tf||(got&&i!=next)){*why="the table's colour taken apart otherwise";goto done;}
   out[a[3]]=a[1];at[a[3]]=i;next=i+len;if((got|=1u<<a[3])==7)cut=i+len;}break;
  default:break;
  }
  if(op==247&&P127_IN(1))dec[a[0]]|=4;
#undef P127_IN
 }
 *why="not this shader";
 if(!ext||!tf||!fn||!cut||cut<fn||ni!=3)goto done;
 o=malloc((n+512)*4);if(!o){*why="no memory";goto done;}
 size_t k=0;uint32_t id=bound;
#define P127_E(...) do{const uint32_t v_[]={__VA_ARGS__};o[k++]=(uint32_t)(sizeof v_/4)<<16|v_[0];memcpy(o+k,v_+1,sizeof v_-4);k+=sizeof v_/4-1;}while(0)
#define P127_OP(r,...) const uint32_t r=id++;P127_E(__VA_ARGS__)
 memcpy(o,w,fn*4);k=fn;
 enum{K_ZERO,K_ONE,K_TOP,K_TINY,K_L0,K_L1,K_G1,K_Q0,K_Q1,K_B0,K_B1,K_PART,K_NUM};static const float num[K_NUM]={0,1,65504,1e-6f,.2f,.5f,.1f,.45f,.75f,.6f,.9f,P127_MIX};uint32_t c[K_NUM];
 for(int j=0;j<K_NUM;j++){uint32_t bits;memcpy(&bits,&num[j],4);c[j]=id++;P127_E(43,tf,c[j],bits);}
 const size_t from=k;memcpy(o+k,w+fn,(cut-fn)*4);k+=cut-fn;
 uint32_t t[3];for(int j=0;j<3;j++){t[j]=id++;o[from+at[j]-fn+2]=t[j];}                                  /* what the table gives, under other names; the old ones get the result */
 P127_OP(r,12,tf,r,ext,81,in[0],c[K_ZERO],c[K_TOP]);P127_OP(g,12,tf,g,ext,81,in[1],c[K_ZERO],c[K_TOP]);P127_OP(b0,12,tf,b0,ext,81,in[2],c[K_ZERO],c[K_TOP]);
 P127_OP(b,12,tf,b,ext,80,b0,c[K_TINY]);
 P127_OP(pr,136,tf,pr,r,b);P127_OP(pg0,136,tf,pg0,g,b);P127_OP(pr1,12,tf,pr1,ext,79,pr,c[K_ONE]);P127_OP(pg,12,tf,pg,ext,79,pg0,c[K_ONE]);
 P127_OP(lead,131,tf,lead,c[K_ONE],pr1);P127_OP(over,131,tf,over,pg,pr1);
 P127_OP(m0,12,tf,m0,ext,80,t[0],t[1]);P127_OP(m1,12,tf,m1,ext,80,m0,t[2]);P127_OP(most,12,tf,most,ext,80,m1,c[K_TINY]);
 P127_OP(l0,12,tf,l0,ext,79,t[0],t[1]);P127_OP(l1,12,tf,l1,ext,79,l0,t[2]);P127_OP(grey,136,tf,grey,l1,most);
 P127_OP(s0,12,tf,s0,ext,49,c[K_L0],c[K_L1],lead);P127_OP(s1,12,tf,s1,ext,49,c[K_ZERO],c[K_G1],over);
 P127_OP(s2,12,tf,s2,ext,49,c[K_Q0],c[K_Q1],grey);P127_OP(s3,12,tf,s3,ext,49,c[K_B0],c[K_B1],most);
 P127_OP(w0,133,tf,w0,s0,s1);P127_OP(w1,133,tf,w1,s2,s3);P127_OP(w2,133,tf,w2,w0,w1);P127_OP(part,133,tf,part,w2,c[K_PART]);
 const uint32_t p[3]={pr1,pg,c[K_ONE]};
 for(int j=0;j<3;j++){P127_OP(own,133,tf,own,most,p[j]);P127_OP(d,131,tf,d,own,t[j]);P127_OP(e,133,tf,e,d,part);P127_E(129,tf,out[j],t[j],e);}
 memcpy(o+k,w+cut,(n-cut)*4);k+=n-cut;
#undef P127_OP
#undef P127_E
 o[3]=id;*on=k;*why="";
done:
 free(dec);free(val);return o;
}
/* the binding of the game's constants in a module of p112_pics, 0 for any other */
static inline uint32_t p127_bind(uint64_t hash,size_t n){return p112_known(hash,n)?hash==p112_pics[2].hash?259u:260u:0u;}
#endif
