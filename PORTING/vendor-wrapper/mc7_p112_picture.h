/* SPDX-License-Identifier: GPL-3.0-or-later
 * P112 (118.40.193): FC 27's last full-screen pass without the work its settings leave out.
 *
 * The pass that puts the interface over the picture (6c1b070417bfd32e in play, 4818965724d6d261 elsewhere; 1.2 to 1.5 ms of GPU a frame at 1080p in the
 * profiles of the 192 run, where a plain full-screen pass takes 0.55) goes on, for every pixel, to encode the colour, apply the contrast setting, decode it
 * and mix in the colour-blind filter. With the contrast in the middle (0) and the filter off (0), encode and decode undo each other and the filter's mix is
 * the colour itself: six powers and a matrix or two for the value it had before, but for the last bits of their rounding. The module gets a branch at that
 * point: both settings 0 and no alpha test, the clamped colour is written and the shader ends; otherwise it goes on as it was made.
 *
 * 202: and the pass that puts the scene alone into an 8-bit picture (ab2b6579dacf38a0, 1.1 ms a frame), which does the same.
 *
 * Used for exactly the three reviewed modules (their words are hashed), only after the validator accepts the result. MC7_FC_PIC=0: as the game has them. */
#ifndef MC7_P112_PICTURE_H
#define MC7_P112_PICTURE_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define P112_KEY_PLAY UINT64_C(0x6c1b070417bfd32e)
#define P112_KEY_OTHER UINT64_C(0x4818965724d6d261)
#define P112_KEY_EARLY UINT64_C(0xab2b6579dacf38a0)   /* the scene through the same table into an 8-bit picture, without the interface */
static __attribute__((unused)) bool p112_on;   /* set once, before the library is built */
/* The module with the branch (malloc'd), or NULL and why. bind: the binding of the game's constants, c3. */
static inline uint32_t *p112_cut(const uint32_t *w,size_t n,uint32_t bind,size_t *on,const char **why){
 *why="not a module";
 if(!w||n<5||w[0]!=0x07230203u||w[3]>1u<<20)return NULL;
 const uint32_t bound=w[3];uint8_t *dec=calloc(bound,1);int32_t *val=calloc(bound,4);uint32_t *o=NULL;
 if(!dec||!val){*why="no memory";goto done;}
 uint32_t ext=0,tf=0,tb=0,tu=0,ti=0,tv=0,pu=0,out=0,c3=0,spec=0,pb=0,lb=0,ex=0,xyz[3]={0},nx=0,open=0;size_t fn=0,cut=0,fe=0;
 for(size_t i=5;i<n;i+=w[i]>>16){
  const uint32_t op=w[i]&0xffffu,len=w[i]>>16,*a=w+i+1;
  if(!len||i+len>n){*why="cut short";goto done;}
#define P112_IN(k) (len>(k)&&a[(k)-1]<bound)
  switch(op){
  case 11:if(P112_IN(1)&&len==6&&!memcmp(a+1,"GLSL.std.450",13))ext=a[0];break;                       /* OpExtInstImport */
  case 20:tb=a[0];break;                                                                               /* OpTypeBool, Int, Float, Vector, Pointer */
  case 21:if(len==4&&a[1]==32){if(a[2])ti=a[0];else tu=a[0];}break;
  case 22:if(a[1]==32)tf=a[0];break;
  case 23:if(a[1]==tf&&a[2]==4)tv=a[0];break;
  case 32:if(a[1]==2&&a[2]==tf)pu=a[0];break;
  case 71:if(len==4&&P112_IN(1)){if(a[1]==30&&!a[2])dec[a[0]]|=1;if(a[1]==33&&a[2]==bind)dec[a[0]]|=2;if(a[1]==1&&a[2]==1)spec=a[0];}break;   /* Location 0, c3's binding, SpecId 1 */
  case 43:if(len==4&&P112_IN(2)&&(a[0]==ti||a[0]==tu)&&a[2]<1u<<20)val[a[1]]=(int32_t)a[2]+1;break;     /* OpConstant: +1, 0 not one */
  case 59:if(P112_IN(2)){if(a[2]==3&&(dec[a[1]]&1))out=a[1];if(a[2]==2&&(dec[a[1]]&2))c3=a[1];}break;    /* OpVariable, Output and Uniform */
  case 54:if(fn){*why="more than one function";goto done;}fn=i;break;
  case 56:fe=i;break;
  case 245:case 246:*why=op==245?"a phi":"a loop";goto done;
  case 247:open++;break;                                                                                /* OpSelectionMerge: its label closes it */
  case 248:if(P112_IN(1)&&(dec[a[0]]&4))open--;break;
  case 65:if(len==7&&a[2]==c3&&a[3]<bound&&a[4]<bound&&a[5]<bound&&val[a[3]]==1&&val[a[4]]==13&&val[a[5]]==1)pb=a[1];break;   /* c3[12].x, the brightness */
  case 61:if(pb&&a[2]==pb)lb=a[1];break;
  case 12:if(lb&&len==6&&a[2]==ext&&a[3]==29&&a[4]==lb)ex=a[1];break;                                    /* exp2 of it */
  case 133:if(ex&&(a[3]==ex||a[2]==ex)){if(nx==3){*why="another use of the brightness";goto done;}if(open){*why="inside a branch";goto done;}
   xyz[nx++]=a[1];if(nx==3)cut=i+len;}break;
  default:break;
  }
  if(op==247&&P112_IN(1))dec[a[0]]|=4;
#undef P112_IN
 }
 *why="not this shader";
 if(!ext||!tf||!tb||!tu||!ti||!tv||!pu||!out||!c3||!spec||!cut||!fn||fe<cut)goto done;
 o=malloc((n+128)*4);if(!o){*why="no memory";goto done;}
 size_t k=0;uint32_t id=bound;
#define P112_E(...) do{const uint32_t v_[]={__VA_ARGS__};o[k++]=(uint32_t)(sizeof v_/4)<<16|v_[0];memcpy(o+k,v_+1,sizeof v_-4);k+=sizeof v_/4-1;}while(0)
 memcpy(o,w,fn*4);k=fn;
 const uint32_t i0=id++,i1=id++,i3=id++,i11=id++,i12=id++,u0=id++,f0=id++,f1=id++;
 P112_E(43,ti,i0,0);P112_E(43,ti,i1,1);P112_E(43,ti,i3,3);P112_E(43,ti,i11,11);P112_E(43,ti,i12,12);P112_E(43,tu,u0,0);P112_E(43,tf,f0,0);P112_E(43,tf,f1,0x3f800000u);
 memcpy(o+k,w+fn,(cut-fn)*4);k+=cut-fn;
 const uint32_t p1=id++,l1=id++,p2=id++,l2=id++,b1=id++,b2=id++,b3=id++,b4=id++,b5=id++,merge=id++,fast=id++,slow=id++,v=id++;uint32_t c[3];
 P112_E(65,pu,p1,c3,i0,i12,i1);P112_E(61,tf,l1,p1);                                                     /* contrast */
 P112_E(65,pu,p2,c3,i0,i11,i3);P112_E(61,tf,l2,p2);                                                     /* how much of the colour-blind filter */
 P112_E(180,tb,b1,l1,f0);P112_E(180,tb,b2,l2,f0);P112_E(170,tb,b3,spec,u0);P112_E(167,tb,b4,b1,b2);P112_E(167,tb,b5,b4,b3);
 P112_E(247,merge,0);P112_E(250,b5,fast,slow);P112_E(248,fast);
 for(int j=0;j<3;j++){c[j]=id++;P112_E(12,tf,c[j],ext,81,xyz[j],f0,f1);}                                 /* NClamp, as the shader's own last step */
 P112_E(80,tv,v,c[0],c[1],c[2],f1);P112_E(62,out,v);P112_E(253);P112_E(248,slow);
 memcpy(o+k,w+cut,(fe-cut)*4);k+=fe-cut;
 P112_E(248,merge);P112_E(255);                                                                          /* (both sides end the shader) */
 memcpy(o+k,w+fe,(n-fe)*4);k+=n-fe;
#undef P112_E
 o[3]=id;*on=k;*why="";
done:
 free(dec);free(val);return o;
}
static const struct { uint64_t hash;size_t words; } p112_pics[]={{UINT64_C(0xc55bce5f3d7e62ea),3923},{UINT64_C(0x42dcc642484e4eb4),4116},{UINT64_C(0x7af096862e65b80d),3667}};
static inline bool p112_known(uint64_t hash,size_t n){for(unsigned i=0;i<3;i++)if(p112_pics[i].hash==hash&&p112_pics[i].words==n)return true;return false;}
#endif
