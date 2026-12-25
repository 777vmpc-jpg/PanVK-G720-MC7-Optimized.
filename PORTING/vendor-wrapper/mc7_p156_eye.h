/* SPDX-License-Identifier: GPL-3.0-or-later
 * P156 (118.40.217): FC 27's exposure without its delay, in the light itself.
 *
 * The game measures a picture on the GPU, reads the result back two or three pictures later and lets its exposure follow. The values a device recorded in 174
 * (picture by picture, exposure and scene light as natural logs) show what that does at a cut: 4.4 to 7.9, dark to light, and up to three pictures are drawn with the
 * exposure of the dark shot, eleven times the light they should have; 7.9 to 4.7 and it takes six to ten pictures out of the dark. Inside a shot, where the camera passes
 * from a stand to the sky, the exposure moves by up to a third from one picture to the next. In 680 pictures there it jumped by a tenth or more 148 times without a cut.
 * The flashes and swings that were looked for since 178 have this shape. P103 to P153 worked on the finished picture, where what was too
 * bright is gone already.
 *
 * The scene's own light does not depend on the exposure, and it is known in the same frame, before the pass that turns light into the picture. So:
 *  - the module that measures a tile (test_p97/tile.comp, P97) also leaves the exposure the frame was drawn with;
 *  - the one that adds the tiles up (mean.comp, -DEYE) decides what this picture should have: at a cut at once what the game is going to settle at; inside a shot it follows
 *    the game slowly, and once the match's play has been seen a camera that has more than play gives back almost half of it (218: none is ever brought up). In play the game's own exposure is what it ends at;
 *  - the pixel shaders that turn light into the picture (six in FC 27, for the picture with and without interface: they multiply the scene by c3[4].x and go through a
 *    32-cubed table) multiply by the ratio of the two as well. They leave c3[4].x for the next picture.
 * What the game measures is the scene's own light, so it never sees the change.
 *
 * All three are known by what they are, not by a hash. Without both features (fragmentStoresAndAtomics, bufferDeviceAddress) or with a module missing, or for the first two
 * pictures, or for what is not a number: as the game has it.
 *
 * 219: off unless MC7_FC_EYE=1. The game's exposure is two numbers, the one the scene is drawn with and c3[4].x; 174's log held only the first, which lags. In the video of the 218 run
 * the first three pictures after a cut came out three times too light (play to a close shot), or the picture went to a third of its light for three pictures and back (the start of a
 * dissolve into play), at every change between the two; videos of 215, 216 and earlier, with the game's own exposure, have none of it in some 120 cuts. So the second number makes up for the
 * lag of the first, and by more than the e^1 that is allowed for it above: the rest came through. What is left on is P158. */
#ifndef MC7_P156_EYE_H
#define MC7_P156_EYE_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_p97_spv.h"
enum{P156_NONE=0,P156_TILE,P156_MEAN,P156_GRASS,P156_PICTURE,P156_BYTES=64+1024+16};
/* floats of the state, as mean.comp's Eye has them */
enum{P156_WANT=0,P156_PRE,P156_REF,P156_VALID,P156_LIGHT,P156_PLAY,P156_PLAYS,P156_AGE,P156_EXPOSURE,P156_SCENE,P156_STILL,P156_MOTION,P156_POST,P156_KIND,P156_CUTS,P156_MENUS};
#define P156_MARK_TILE 0x36000156u
#define P156_MARK_MEAN 0x36000157u
typedef struct{uint32_t product[3],held;size_t last;uint32_t flt,vec,uint_,uvec2,boolean,glsl,iptr,coord,chain_type,buffer,index[3],load[3],label;size_t ep,types,model,fn,body;}p156_parts;
/* what module this is; for a picture shader p says where its parts are */
static inline int p156_what(const uint32_t *w,size_t n,p156_parts *p){
 memset(p,0,sizeof *p);
 if(!w||n<6||w[0]!=0x07230203u||w[3]<2||w[3]>1u<<20)return P156_NONE;
 /* cheaply first: the stage and, for a pixel shader, a 3D image */
 uint32_t stage=~0u;bool cube=false,mark_t=false,mark_m=false;
 for(size_t i=5;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;if(!len||len>n-i)return P156_NONE;
  if(op==15){if(len<4||stage!=~0u)return P156_NONE;stage=w[i+1];if(stage!=4&&stage!=5)return P156_NONE;}
  if(op==25&&len==9&&w[i+3]==2)cube=true;
  if(op==43&&len==4){mark_t|=w[i+3]==P156_MARK_TILE;mark_m|=w[i+3]==P156_MARK_MEAN;}
  if(op==54)break;
  i+=len;
 }
 if(stage==5)return mark_t&&!mark_m?P156_TILE:mark_m&&!mark_t?n>sizeof p97_mean_spv/4+400?P156_GRASS:P156_MEAN:P156_NONE;
 if(stage!=4||!cube)return P156_NONE;
 const uint32_t bound=w[3];uint8_t *val=calloc(bound,1),*is=calloc(bound,1);int r=P156_NONE;   /* val: 1 for 0, 5 for 4; is: 1 a chain to c3[4].x, 2 its load, 3 the product */
 if(!val||!is)goto done;
 uint32_t loads=0,muls=0,kept=0,var=0,blocks=0;bool pack=false,used=false;
#define ID(x) ((x)<bound?(x):0u)
 for(size_t i=5;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu,*a=w+i+1;if(!len||len>n-i)goto done;
  switch(op){
  case 11:if(len==6&&!memcmp(a+1,"GLSL.std.450\0\0\0",16))p->glsl=a[0];break;
  case 14:if(len!=3||a[0]||p->model)goto done;p->model=i;break;                       /* logical addressing, once */
  case 15:p->ep=i;break;
  case 20:if(len==2)p->boolean=a[0];break;
  case 21:if(len==4&&a[1]==32&&!a[2])p->uint_=a[0];break;
  case 22:if(len==3&&a[1]==32)p->flt=a[0];break;
  case 23:if(len==4&&p->flt&&a[1]==p->flt&&a[2]==4)p->vec=a[0];else if(len==4&&p->uint_&&a[1]==p->uint_&&a[2]==2)p->uvec2=a[0];break;
  case 32:if(len==4&&a[1]==1&&p->vec&&a[2]==p->vec)p->iptr=a[0];break;
  case 43:if(len==4&&(a[2]==0||a[2]==4)&&a[0]!=p->flt)val[ID(a[1])]=(uint8_t)(a[2]+1);break;
  case 54:if(p->fn)goto done;p->fn=i;break;                                            /* one function */
  case 71:if(len==4&&a[1]==11&&a[2]==15)p->coord=a[0];break;
  case 248:blocks++;if(!p->label){p->label=a[0];p->body=i+len;}break;
  case 59:if(p->label&&p->body==i)p->body=i+len;break;
  case 65:if(len==7&&val[ID(a[3])]==1&&val[ID(a[4])]==5&&val[ID(a[5])]==1){
    if(p->buffer&&p->buffer!=a[2])break;
    p->buffer=a[2];p->chain_type=a[0];memcpy(p->index,a+3,12);is[ID(a[1])]=1;}break;
  case 61:if(len>=4&&is[ID(a[2])]==1){if(loads<3)p->load[loads]=a[1];loads++;is[ID(a[1])]=2;}else if(len>=4&&var&&a[2]==var&&muls<3)used=true;break;
  case 133:if(len==5&&(is[ID(a[2])]==2||is[ID(a[3])]==2)){if(muls<3)p->product[muls]=a[1];if(++muls==3){p->last=i+len;if(!used&&blocks==1)p->held=1;}is[ID(a[1])]=3;}break;
  case 62:if(len>=3&&is[ID(a[1])]==3&&muls<3){if(var)used=true;var=a[0];}break;               /* one of them left in a variable before the third is made */
  case 12:if(len>=6){if(a[3]==58)pack=true;if(muls<3)for(uint32_t j=4;j+1<len;j++)used|=is[ID(a[j])]==3;for(uint32_t j=4;j+1<len;j++)if(is[ID(a[j])]==3)kept++;else if(is[ID(a[j])]==2)loads=99;}break;
  default:break;
  }
  if(!p->types&&op>=19&&op<=33)p->types=i;
  i+=len;
 }
#undef ID
 if(loads==3&&muls==3&&kept>=2&&pack&&p->flt&&p->vec&&p->glsl&&p->model&&p->ep>p->model&&p->types>p->ep&&p->fn>p->types&&p->body>p->fn)r=P156_PICTURE;
done:
 free(val);free(is);return r;
}
/* one of ours with the address in it */
static inline uint32_t *p156_ours(const uint32_t *v,size_t m,uint64_t state,size_t *on){
 uint32_t *o=malloc(m*4);if(!o)return NULL;
 memcpy(o,v,m*4);uint32_t id[2]={0};unsigned set=0;
 for(size_t i=5;i<m&&o[i]>>16;i+=o[i]>>16){
  if((o[i]&0xffffu)==71&&o[i]>>16==4&&o[i+2]==1&&(o[i+3]==2||o[i+3]==3))id[o[i+3]-2]=o[i+1];
  if((o[i]&0xffffu)==50&&o[i]>>16==4)for(unsigned j=0;j<2;j++)if(id[j]&&id[j]==o[i+2]){o[i+3]=(uint32_t)(state>>(32*j));set|=1u<<j;}
 }
 if(set!=3){free(o);return NULL;}
 *on=m;return o;
}
/* is word j of an instruction one it reads, for what these shaders do with a colour */
static inline bool p156_reads(uint32_t op,uint32_t j){return op==12?j>=5:op==62?j==2:op==80||(op>=126&&op<=190)?j>=3:false;}
/* white (P158, 118.40.218): what stands well over the pitch, a white shirt or a face in the sun, is held back here, while it is still light: x is a colour's mean over
 * P156_WHITE_AT, and all three parts get (1+x^4)^(-white/400). With 40 the pitch keeps 99.8 %, half of white 86 %, a shirt in the sun 66 %. The game's table and the present's
 * curve only flatten what is too much, so the folds were gone: a shirt twice and one three times as light came out alike. */
#define P156_WHITE_AT 0.36f
/* a picture shader with the exposure of the state at `state`; store: it may write there. state 0 (219): only the whites held back, nothing is read from memory */
static inline uint32_t *p156_picture(const uint32_t *w,size_t n,const p156_parts *p,uint64_t state,bool store,unsigned white,size_t *on){
 uint32_t *o=malloc((n+512)*4);if(!o)return NULL;
 size_t k=0;uint32_t id=w[3];uint32_t flt=p->flt,uint_=p->uint_,uvec2=p->uvec2,boolean=p->boolean,iptr=p->iptr,coord=p->coord;
#define COPY(a,b) do{memcpy(o+k,w+(a),((b)-(a))*4);k+=(b)-(a);}while(0)
#define P(...) do{const uint32_t x_[]={__VA_ARGS__};memcpy(o+k,x_,sizeof x_);k+=sizeof x_/4;}while(0)
 const bool eye=state!=0;if(!eye){if(!white||!p->held)return free(o),NULL;store=false;}
 static const char ext[32]="SPV_KHR_physical_storage_buffer";uint32_t x[8];memcpy(x,ext,32);
 size_t c=5;while(c<p->model&&(w[c]&0xffffu)==17)c+=w[c]>>16;
 COPY(0,c);if(eye){P(2u<<16|17u,5347u,9u<<16|10u);memcpy(o+k,x,32);k+=8;}COPY(c,p->model);
 P(3u<<16|14u,eye?5348u:w[p->model+1],w[p->model+2]);
 const bool own=store&&!coord;if(own)coord=id++;
 const size_t end=p->ep+(w[p->ep]>>16),at_ep=k+(p->ep-p->model-3);
 COPY(p->model+3,end);if(own){o[at_ep]+=1u<<16;P(coord);}
 COPY(end,p->types);if(own)P(4u<<16|71u,coord,11u,15u);
 COPY(p->types,p->fn);
 if(own){if(!iptr){iptr=id++;P(4u<<16|32u,iptr,1u,p->vec);}P(4u<<16|59u,iptr,coord,1u);}
 if(eye&&!boolean){boolean=id++;P(2u<<16|20u,boolean);}
 if(eye&&!uint_){uint_=id++;P(4u<<16|21u,uint_,32u,0u);}
 if(eye&&!uvec2){uvec2=id++;P(4u<<16|23u,uvec2,uint_,2u);}
 enum{ONE,MINUS,THREE,MTHREE,LEAST,KNEE,POWER,NUM};const float num[NUM]={1,-1,3,-3,1e-30f,1.0f/(3.0f*P156_WHITE_AT),-(float)white/400.0f};const bool hold=white&&p->held;uint32_t v[NUM];
 for(int j=0;j<NUM;j++){uint32_t b;if(!eye&&j!=ONE&&j!=KNEE&&j!=POWER)continue;memcpy(&b,&num[j],4);v[j]=id++;P(4u<<16|43u,flt,v[j],b);}
 const uint64_t post=state+4u*P156_POST;const uint32_t lo=id++,hi=id++,at=id++,lo2=id++,hi2=id++,at2=id++,sp=id++,sf=id++,zero=id++;
 if(eye){
 P(4u<<16|43u,uint_,lo,(uint32_t)state,4u<<16|43u,uint_,hi,(uint32_t)(state>>32),5u<<16|44u,uvec2,at,lo,hi);
 P(4u<<16|43u,uint_,lo2,(uint32_t)post,4u<<16|43u,uint_,hi2,(uint32_t)(post>>32),5u<<16|44u,uvec2,at2,lo2,hi2);
 P(4u<<16|32u,sp,5349u,p->vec,4u<<16|32u,sf,5349u,flt,4u<<16|43u,uint_,zero,0u);
 }
 COPY(p->fn,p->body);
#define OP(r,...) const uint32_t r=id++;P(__VA_ARGS__)
 uint32_t last=p->label,times=0;
 if(eye){
 OP(ptr,4u<<16|124u,sp,ptr,at);OP(s,6u<<16|61u,p->vec,s,ptr,2u,16u);
 OP(want,5u<<16|81u,flt,want,s,0u);OP(pre,5u<<16|81u,flt,pre,s,1u);OP(ref,5u<<16|81u,flt,ref,s,2u);OP(valid,5u<<16|81u,flt,valid,s,3u);
 OP(d0,5u<<16|131u,flt,d0,want,pre);uint32_t d=d0,mine=0;
 if(store){
  OP(ch,7u<<16|65u,p->chain_type,ch,p->buffer,p->index[0],p->index[1],p->index[2]);OP(ld,4u<<16|61u,flt,ld,ch);mine=ld;
  OP(m,7u<<16|12u,flt,m,p->glsl,80u,ld,v[LEAST]);OP(l,6u<<16|12u,flt,l,p->glsl,28u,m);OP(q,5u<<16|131u,flt,q,l,ref);
  OP(ours,8u<<16|12u,flt,ours,p->glsl,81u,q,v[MINUS],v[ONE]);OP(d1,5u<<16|131u,flt,d1,d0,ours);d=d1;
 }
 OP(dc,8u<<16|12u,flt,dc,p->glsl,81u,d,v[MTHREE],v[THREE]);OP(g0,6u<<16|12u,flt,g0,p->glsl,27u,dc);
 OP(ok,5u<<16|190u,boolean,ok,valid,v[THREE]);OP(gain,6u<<16|169u,flt,gain,ok,g0,v[ONE]);times=gain;
 if(store){                                                                            /* the first pixel leaves the game's factor */
  OP(z,4u<<16|61u,p->vec,z,coord);OP(cx,5u<<16|81u,flt,cx,z,0u);OP(cy,5u<<16|81u,flt,cy,z,1u);OP(ux,4u<<16|109u,uint_,ux,cx);OP(uy,4u<<16|109u,uint_,uy,cy);
  OP(any,5u<<16|197u,uint_,any,ux,uy);OP(first,5u<<16|170u,boolean,first,any,zero);const uint32_t in=id++,out=id++;
  P(3u<<16|247u,out,0u,4u<<16|250u,first,in,out,2u<<16|248u,in);OP(pf,4u<<16|124u,sf,pf,at2);P(5u<<16|62u,pf,mine,2u,4u,2u<<16|249u,out,2u<<16|248u,out);last=out;
 }
 }
 uint32_t to[3]={0},var[2]={0};
 for(size_t i=p->body;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;COPY(i,i+len);
  if(op==245)for(uint32_t j=4;j<len;j+=2)if(o[k-len+j]==p->label)o[k-len+j]=last;       /* a phi that came from the first block */
  if(times&&op==61&&(w[i+2]==p->load[0]||w[i+2]==p->load[1]||w[i+2]==p->load[2])){const uint32_t raw=id++;o[k-len+2]=raw;P(5u<<16|133u,flt,w[i+2],raw,times);}
  if(hold&&op==62&&w[i+2]==p->product[0])var[0]=w[i+1];else if(hold&&op==62&&w[i+2]==p->product[1])var[1]=w[i+1];
  if(hold&&i+len==p->last){                                                            /* 218: the three are made: what is much lighter than the pitch is held back, all three alike */
   OP(s0,5u<<16|129u,flt,s0,p->product[0],p->product[1]);OP(s1,5u<<16|129u,flt,s1,s0,p->product[2]);OP(s2,5u<<16|133u,flt,s2,s1,v[KNEE]);
   OP(s3,5u<<16|133u,flt,s3,s2,s2);OP(s4,5u<<16|133u,flt,s4,s3,s3);OP(s5,5u<<16|129u,flt,s5,s4,v[ONE]);OP(s6,7u<<16|12u,flt,s6,p->glsl,26u,s5,v[POWER]);
   for(int j=0;j<3;j++){to[j]=id++;P(5u<<16|133u,flt,to[j],p->product[j],s6);}
   for(int j=0;j<2;j++)if(var[j])P(3u<<16|62u,var[j],to[j]);
  }else if(hold&&i>=p->last)for(uint32_t j=1;j<len;j++)if(p156_reads(op,j))for(int m=0;m<3;m++)if(o[k-len+j]==p->product[m])o[k-len+j]=to[m];
  i+=len;
 }
#undef OP
#undef P
#undef COPY
 o[3]=id;*on=k;return o;
}
/* The module to make instead (malloc'd), or NULL for any that is none of the three. what: which it is. state 0: the exposure is the game's, only a picture shader's whites change */
static inline uint32_t *p156_eye(const uint32_t *w,size_t n,uint64_t state,bool store,unsigned white,int *what,size_t *on){
 p156_parts p;*what=p156_what(w,n,&p);
 if(!*what||state&15u||(!state&&*what!=P156_PICTURE))return NULL;
 switch(*what){
 case P156_TILE:return p156_ours(p97_tile_eye_spv,sizeof p97_tile_eye_spv/4,state,on);
 case P156_MEAN:return p156_ours(p97_mean_eye_spv,sizeof p97_mean_eye_spv/4,state,on);
 case P156_GRASS:return p156_ours(p97_grass_eye_spv,sizeof p97_grass_eye_spv/4,state,on);
 default:return p156_picture(w,n,&p,state,store,white,on);
 }
}
#endif
