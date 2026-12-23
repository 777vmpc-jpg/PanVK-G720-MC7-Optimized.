/* SPDX-License-Identifier: GPL-3.0-or-later
 * P103 (118.40.182): the strongest whites of FC 27's picture held back where the
 * picture reaches the screen: in the host's own last draw.
 *
 * 179 to 181 did it at the end of the game's pixel shader ab2b6579dacf38a0. The 181 run
 * settled that this never reached the screen: with MC7_FC_REPLAY=40 (nothing above 102 of
 * 255) the log says the shader was replaced and 1851 frames were drawn with that curve, and
 * the photos of the same run show 255 in sky, shirts and boards; the pitch view, too, runs
 * smoothly to 250 where its curve ends at 221. Some later pass of the game makes the
 * shown picture again. Whatever makes it, the host then puts it on the swapchain image with
 * one covering triangle and one of its own pixel shaders: SGSR 1, FSR 1 (RCAS or EASU), the
 * CRT look or the plain turned copy. Those five modules are recognised by their exact words
 * (vka_present_*.h of the host, b208b0cc) when they are created, and get the curve there.
 *
 * What they read and write is what the screen shows (sRGB coded, a UNORM image), so the
 * curves are in screen values: a colour whose luma l is above the knee k is scaled to luma
 * k + d/(1+A d), d = l-k, so that l = 1 comes out at `top`. The slope at the knee is 1,
 * the hue stays, everything below is as it was. From 70 % to 82 % (45 and 64 % of light, 209
 * of 255), and since 183 the same in play, replays, cutscenes and close shots: 182 ended
 * replays at 184 and play at 221, so one shirt was grey in one and white in the other (what
 * makes close shots too bright is the exposure, see mc7_p97_exposure.h).
 * MC7_FC_HILIGHT=<top in percent of light>, MC7_FC_REPLAY=<another top for replays and
 * close shots, in percent of the screen's scale>, from 40 % or less up; 0 or 100 off. Text and scores are in the picture by then, and are held too.
 *
 * Which curve a frame needs comes with the draw: a viewport of one depth between 0.6 (play)
 * and 0.7 (replay), which the shader reads from gl_FragCoord.z; the triangle lies at 0 and
 * there is no depth image. Any other depth, so the host's own 0 to 1: the picture as it was
 * (menus, the launcher's overlay, FSR's first pass).
 *
 * The patch: before each return of the entry function, the colour written to output
 * 0 is loaded, scaled and stored again. Only plain operations, no new capability;
 * gl_FragCoord is added to the inputs, or taken if it is there.
 * Another shape than one 32-bit vec4 at location 0: no patch.
 */
#ifndef MC7_P103_PRESENT_H
#define MC7_P103_PRESENT_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
enum{P101_KNEE=45,P101_TOP=64,P101_REPLAY=0};   /* percent: of light, of light, of the screen's scale (0: as in play) */
#define P101_Z_PLAY 0.6f
#define P101_Z_SPAN 0.1f
/* MC7_FC_HILIGHT: 50 to 99; 0 or 100 off (0 returned); anything else the default */
static inline uint32_t p101_top(const char *s){
 if(!s||!*s)return P101_TOP;
 char *end;const long v=strtol(s,&end,10);
 if(*end||v<0)return P101_TOP;
 return !v||v>=100?0u:v<50?50u:(uint32_t)v;
}
/* MC7_FC_REPLAY: 40 to 99; 0 or 100 off (0 returned); anything else the default */
static inline uint32_t p101_replay(const char *s){
 if(!s||!*s)return P101_REPLAY;
 char *end;const long v=strtol(s,&end,10);
 if(*end||v<0)return P101_REPLAY;
 return !v||v>=100?0u:v<40?40u:(uint32_t)v;
}
/* light to the screen's scale */
static inline float p101_screen(float l){return l<=0.0031308f?l*12.92f:1.055f*powf(l,1.0f/2.4f)-0.055f;}
/* knee and A of the two curves; top 0: none of its own */
typedef struct{float k,a;}p101_bend;
static inline p101_bend p101_bend_of(float k,float top){const float r=1.0f-k;return (p101_bend){k,(r/(top-k)-1.0f)/r};}
static inline p101_bend p101_play(uint32_t top){return p101_bend_of(p101_screen(P101_KNEE/100.0f),top?p101_screen(top/100.0f):1.0f);}
static inline p101_bend p101_close(uint32_t top,uint32_t replay){return replay?p101_bend_of(0.555f*replay/100.0f,replay/100.0f):p101_play(top);}
/* the curve itself, for the tests: luma in, luma out */
static inline float p101_curve(float l,p101_bend b){const float d=l-b.k;return d>0?b.k+d/(1.0f+b.a*d):l;}
/* The patched words (malloc'd), or NULL. */
static inline uint32_t *p103_curve(const uint32_t *w,size_t n,uint32_t top,uint32_t replay,size_t *on){
 if(!w||n<6||w[0]!=0x07230203u||(!top&&!replay)||(top&&(top<50||top>99))||(replay&&(replay<40||replay>99)))return NULL;
 const uint32_t bound=w[3];if(bound<2||bound>(1u<<22))return NULL;
 uint32_t entry=0,flt=0,vec=0,boolean=0,ptr=0,iptr=0,var=0,coord=0,nloc=0,returns=0;size_t fn=0,ep=0,types=0;bool in=false;
 for(size_t i=5;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;if(!len||len>n-i)return NULL;
  if(op==15&&len>=4){if(w[i+1]!=4||entry)return NULL;entry=w[i+2];ep=i;}   /* one entry point, a pixel shader */
  else if(op==22&&len==3&&w[i+2]==32)flt=w[i+1];
  else if(op==20&&len==2)boolean=w[i+1];
  else if(op==23&&len==4&&flt&&w[i+2]==flt&&w[i+3]==4)vec=w[i+1];
  else if(op==32&&len==4&&w[i+2]==3&&vec&&w[i+3]==vec&&!ptr)ptr=w[i+1];
  else if(op==32&&len==4&&w[i+2]==1&&vec&&w[i+3]==vec&&!iptr)iptr=w[i+1];
  else if(op==71&&len==4&&w[i+2]==11&&w[i+3]==15)coord=w[i+1];
  else if(op==54&&len==5){if(!fn)fn=i;in=w[i+2]==entry;}
  else if(op==56)in=false;
  else if(op==253&&in)returns++;
  if(!types&&op>=19&&op<=33)types=i;
  i+=len;
 }
 if(!entry||!types||types<ep||!flt||!vec||!ptr||!fn||!returns)return NULL;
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
 const size_t cap=n+80+(size_t)returns*184;uint32_t *o=malloc(cap*4);if(!o)return NULL;   /* 178 words before each return */
 uint32_t id=bound;size_t k=0;
#define COPY(a,b) do{memcpy(o+k,w+(a),((b)-(a))*4);k+=(b)-(a);}while(0)
#define P(...) do{const uint32_t x_[]={__VA_ARGS__};memcpy(o+k,x_,sizeof x_);k+=sizeof x_/4;}while(0)
 if(coord)COPY(0,fn);
 else{                                        /* one input more: in the entry point's list, a decoration, a variable */
  coord=id++;const size_t end=ep+(w[ep]>>16);
  COPY(0,end);o[ep]+=1u<<16;P(coord);
  COPY(end,types);P(4u<<16|71u,coord,11u,15u);
  COPY(types,fn);
  if(!iptr){iptr=id++;P(4u<<16|32u,iptr,1u,vec);}
  P(4u<<16|59u,iptr,coord,1u);
 }
 if(!boolean){boolean=id++;P(2u<<16|20u,boolean);}
 const p101_bend bp=p101_play(top),bc=p101_close(top,replay);
 const float val[12]={0.2126f,0.7152f,0.0722f,bp.k,bp.a,1.0f,0.0f,bc.k-bp.k,bc.a-bp.a,P101_Z_PLAY,1.0f/P101_Z_SPAN,-0.5f};uint32_t c[13];
 for(unsigned j=0;j<12;j++){uint32_t b;memcpy(&b,&val[j],4);c[j]=id++;P(4u<<16|43u,flt,c[j],b);}
 {const float v=1.5f;uint32_t b;memcpy(&b,&v,4);c[12]=id++;P(4u<<16|43u,flt,c[12],b);}
 in=false;
 for(size_t i=fn;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;
  if(op==54)in=w[i+2]==entry;
  else if(op==56)in=false;
  else if(op==253&&in){
   const uint32_t z=id,t=id+13;id+=36;
   P(4u<<16|61u,vec,z,coord);P(5u<<16|81u,flt,z+1,z,2u);                           /* which of the curves: h = 0 play, 1 replay; z+6: one of them */
   P(5u<<16|131u,flt,z+2,z+1,c[9]);P(5u<<16|133u,flt,z+3,z+2,c[10]);
   P(5u<<16|186u,boolean,z+4,z+3,c[11]);P(5u<<16|184u,boolean,z+5,z+3,c[12]);
   P(5u<<16|167u,boolean,z+6,z+4,z+5);P(6u<<16|169u,flt,z+7,z+6,z+3,c[6]);
   P(5u<<16|133u,flt,z+8,z+7,c[7]);P(5u<<16|129u,flt,z+9,c[3],z+8);                /* its k */
   P(5u<<16|133u,flt,z+10,z+7,c[8]);P(5u<<16|129u,flt,z+11,c[4],z+10);             /* its A */
   P(4u<<16|61u,vec,t,var);                                                       /* the colour */
   for(uint32_t j=0;j<4;j++)P(5u<<16|81u,flt,t+1+j,t,j);
   for(uint32_t j=0;j<3;j++)P(5u<<16|133u,flt,t+5+j,t+1+j,c[j]);
   P(5u<<16|129u,flt,t+8,t+5,t+6);P(5u<<16|129u,flt,t+9,t+8,t+7);                 /* l */
   P(5u<<16|131u,flt,t+10,t+9,z+9);                                               /* d = l-k */
   P(5u<<16|186u,boolean,t+11,t+10,c[6]);                                         /* d > 0: false for not a number */
   P(5u<<16|167u,boolean,t+22,t+11,z+6);                                          /* and a depth that names a curve */
   P(5u<<16|133u,flt,t+12,t+10,z+11);P(5u<<16|129u,flt,t+13,t+12,c[5]);           /* 1+A d */
   P(5u<<16|136u,flt,t+14,t+10,t+13);P(5u<<16|129u,flt,t+15,t+14,z+9);            /* k+d/(1+A d) */
   P(5u<<16|136u,flt,t+16,t+15,t+9);P(6u<<16|169u,flt,t+17,t+22,t+16,c[5]);       /* over l, or 1 */
   for(uint32_t j=0;j<3;j++)P(5u<<16|133u,flt,t+18+j,t+1+j,t+17);
   P(7u<<16|80u,vec,t+21,t+18,t+19,t+20,t+4);P(3u<<16|62u,var,t+21);
  }
  if(k+(n-i)>cap){free(o);return NULL;}
  COPY(i,i+len);i+=len;
 }
#undef P
#undef COPY
 o[3]=id;*on=k;return o;
}
/* The host's present pixel shaders: how many words, FNV-1a over the words, the name. */
static const struct{uint32_t n;uint64_t h;const char *what;}p103_known[]={
 {3340,UINT64_C(0xf5c94fe52d51f098),"SGSR 1"},
 {1092,UINT64_C(0x66b3e92cf177c3fa),"FSR 1 RCAS"},
 {3599,UINT64_C(0x8b49027ed433be16),"FSR 1 EASU"},
 {1565,UINT64_C(0x9191f48952b28ff9),"CRT"},
 {119,UINT64_C(0x39a59491ed5e0f07),"turned copy"},
};
static inline const char *p103_present(const uint32_t *w,size_t n){
 for(size_t i=0;i<sizeof p103_known/sizeof *p103_known;i++)if(n==p103_known[i].n){
  uint64_t h=UINT64_C(14695981039346656037);
  for(size_t j=0;j<n;j++){h^=w[j];h*=UINT64_C(1099511628211);}
  if(h==p103_known[i].h)return p103_known[i].what;
 }
 return NULL;
}
#endif
