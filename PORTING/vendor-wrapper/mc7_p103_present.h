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
 * of 255; 185: 58 to 75 %), and since 183 the same in play, replays, cutscenes and close shots: 182 ended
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
 *
 * P106 (118.40.185): every shot as bright as play, measured on the finished picture. The 184 photos have the pitch at a
 * luma of 102 to 109 in play, 149 in the broadcast view and 167 at a corner, all of them settled: the video holds 149
 * for half a second, then 114 in the next shot, with no drift. So it is no adaptation; some of the game's cameras end
 * brighter than others whatever the exposure mean says (P97), and nothing before the last step sees them all alike.
 * The host's covering triangle now measures the picture it shows (test_p106/level.vert, 576 reads a corner, with the
 * layout's one image opened to the vertex stage) and hands one flat number s to the pixel shader, which scales a colour of
 * luma l by s s/(1+(s-1) l) before the curve above: dark and middle tones by s s, white to s, so that scores and names,
 * which are in the picture, lose less than the pitch. The pitch is brought to what play has, a picture without one to about
 * the same mean; never brighter, never by more than s = 0.6. Same frame, no memory: nothing to adapt after a cut.
 * White now ends at 75 % of the screen's scale (191 of 255) from a knee at 58 %: close shots still had shirts at 207.
 * MC7_FC_LEVEL=<percent of that brightness, 40 to 160>, 0 off; 73 since 189 (the user's choice on the device).
 *
 * 188: the level is held from picture to picture. Its 576 points gave another mean each frame (stripes, players and lines passing them),
 * 1.1 to 1.6 % of light apart: the pitch shimmered, and the score, which stands still, moved four to five times as much in the 185
 * videos as before P106. The pixel shader now stores the level it was given, a vec4 at `state` (a buffer of the driver's, by address),
 * and the vertex shader starts from it: see level.vert. 189: followed at once when it is far off, and by a better sign of a cut. Without the two device features
 * (bufferDeviceAddress, fragmentStoresAndAtomics) the level is measured afresh as before.
 * 190: measured in the vertex stage the 1296 points were read one after the other, by one vertex, with nothing else to run: the host logs have
 * the time a picture takes beyond the game's own GPU work at 2.7 ms (173 to 180), 4.2 (185, measured) and 5.6 (188, measured and held).
 * Now 108 invocations of a compute shader read them just before the pass, the vertex shader hands the level on, and the pixel shader
 * stores nothing. MC7_FC_LIGHT_CS=0, or no compute pipeline: as in 189.
 * MC7_FC_SCENE=<percent of the level, 40 to 130>: replays, cutscenes and close shots, 70 unless set (74 until 193); 100 as play. The draw says which
 * by its first instance.
 *
 * 194: the dark tones of replays, cutscenes and close shots. One shirt of one team in sunlight, in the 192 recording and in captures of a real
 * console with the same version of the game (screen values, median luma): blue 37 to 42 against 22 to 26, the darkest twentieth 20 to 24 against
 * 3 to 11, dark red 28 to 33 against 23 to 27, yellow 140 to 156 against 102 to 135; whole pictures alike, whites already lower here (160 to 175 against 195
 * to 250). So those shots are not too bright, they have a veil over the dark tones, and a lower level only greys them. Behind the level a luma l is scaled by
 * (l l+p p)/(l l+q q), p 0.08 and q 0.12: 0.44 at black, 0.80 at 40 of 255, 0.92 at 77, 0.98 from 150 up; a pure scale, so hue and saturation
 * stay, and it rises with l, so no two tones change places. By the share of the kind the level carries (its second number, modulo 2): at once at
 * a cut, over 45 pictures inside a shot. Play is as it was. MC7_FC_SHADOW=<percent of this, 0 to 100>, 0 off.
 */
#ifndef MC7_P103_PRESENT_H
#define MC7_P103_PRESENT_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "mc7_p106_spv.h"
enum{P101_KNEE=30,P101_TOP=52,P101_REPLAY=0};   /* percent: of light, of light, of the screen's scale (0: as in play) */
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
/* P106: the tone for level s, for the tests: luma in, luma out */
static inline float p106_tone(float l,float s){return l*s*s/(1.0f+(s-1.0f)*l);}
/* 194: the dark tones of the close shots, for the tests: luma in, luma out; kind 0 play, 1 close; shadow in percent */
#define P103_PP 0.0064f
#define P103_QQ 0.0144f
static inline float p103_shade(float l,float kind,uint32_t shadow){return l*(1.0f-kind*(P103_QQ-P103_PP)*(float)shadow/100.0f/(l*l+P103_QQ));}
enum{P106_LOCATION=7};
/* The patched words (malloc'd), or NULL. level: the vertex shader is P106's and gives s at P106_LOCATION */
/* state: where the level is left for the next picture (16 bytes, by address), 0 nowhere */
/* shadow: percent of the darker dark tones in close shots, 0 none; only with a level, which carries the kind */
static inline uint32_t *p103_curve_shadow(const uint32_t *w,size_t n,uint32_t top,uint32_t replay,bool level,uint64_t state,uint32_t shadow,size_t *on){
 if(!level||shadow>100)shadow=0;
 if(!level)state=0;
 if(!w||n<6||w[0]!=0x07230203u||(!top&&!replay&&!level)||(top&&(top<50||top>99))||(replay&&(replay<40||replay>99)))return NULL;
 const uint32_t bound=w[3];if(bound<2||bound>(1u<<22))return NULL;
 uint32_t entry=0,flt=0,vec=0,boolean=0,ptr=0,iptr=0,var=0,coord=0,nloc=0,returns=0,uint_=0,uvec2=0;size_t fn=0,ep=0,types=0,model=0;bool in=false;
 for(size_t i=5;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;if(!len||len>n-i)return NULL;
  if(op==15&&len>=4){if(w[i+1]!=4||entry)return NULL;entry=w[i+2];ep=i;}   /* one entry point, a pixel shader */
  else if(op==22&&len==3&&w[i+2]==32)flt=w[i+1];
  else if(op==20&&len==2)boolean=w[i+1];
  else if(op==21&&len==4&&w[i+2]==32&&!w[i+3])uint_=w[i+1];
  else if(op==23&&len==4&&uint_&&w[i+2]==uint_&&w[i+3]==2)uvec2=w[i+1];
  else if(op==14&&len==3){if(model||w[i+1])return NULL;model=i;}   /* logical addressing, once */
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
 if(nloc!=1||(state&&(!model||ep<model)))return NULL;
 const size_t cap=n+256+(size_t)returns*448;uint32_t *o=malloc(cap*4);if(!o)return NULL;   /* before each return 178 words, 55 more with a level, 49 with the dark tones, 54 to keep the level */
 uint32_t id=bound;size_t k=0;
#define COPY(a,b) do{memcpy(o+k,w+(a),((b)-(a))*4);k+=(b)-(a);}while(0)
#define P(...) do{const uint32_t x_[]={__VA_ARGS__};memcpy(o+k,x_,sizeof x_);k+=sizeof x_/4;}while(0)
 const uint32_t have=coord;uint32_t lev=0;if(!have)coord=id++;
 if(level)lev=id++;
 size_t from=0;
 if(state){                                   /* PhysicalStorageBufferAddresses, its extension, the addressing model */
  static const char ext[32]="SPV_KHR_physical_storage_buffer";uint32_t x[8];memcpy(x,ext,32);
  size_t c=5;while(c<model&&(w[c]&0xffffu)==17)c+=w[c]>>16;
  COPY(0,c);P(2u<<16|17u,5347u,9u<<16|10u);memcpy(o+k,x,32);k+=8;
  COPY(c,model);P(3u<<16|14u,5348u,w[model+2]);from=model+3;
 }
 if(have&&!level)COPY(0,fn);
 else{                                        /* inputs more: in the entry point's list, a decoration, a variable */
  const size_t end=ep+(w[ep]>>16);
  const size_t e=k+(ep-from);COPY(from,end);if(!have){o[e]+=1u<<16;P(coord);}
  if(level){o[e]+=1u<<16;P(lev);}
  COPY(end,types);if(!have)P(4u<<16|71u,coord,11u,15u);
  if(level)P(4u<<16|71u,lev,30u,P106_LOCATION,3u<<16|71u,lev,14u);   /* Location, Flat */
  COPY(types,fn);
  if(!have){if(!iptr){iptr=id++;P(4u<<16|32u,iptr,1u,vec);}P(4u<<16|59u,iptr,coord,1u);}
  if(level){if(!iptr){iptr=id++;P(4u<<16|32u,iptr,1u,vec);}P(4u<<16|59u,iptr,lev,1u);}
 }
 if(!boolean){boolean=id++;P(2u<<16|20u,boolean);}
 const p101_bend bp=p101_play(top),bc=p101_close(top,replay);
 const float val[12]={0.2126f,0.7152f,0.0722f,bp.k,bp.a,1.0f,0.0f,bc.k-bp.k,bc.a-bp.a,P101_Z_PLAY,1.0f/P101_Z_SPAN,-0.5f};uint32_t c[13];
 for(unsigned j=0;j<12;j++){uint32_t b;memcpy(&b,&val[j],4);c[j]=id++;P(4u<<16|43u,flt,c[j],b);}
 {const float v=1.5f;uint32_t b;memcpy(&b,&v,4);c[12]=id++;P(4u<<16|43u,flt,c[12],b);}
 uint32_t cs[3]={0};
 if(shadow){const float v[3]={2.0f,(P103_QQ-P103_PP)*(float)shadow/100.0f,P103_QQ};for(unsigned j=0;j<3;j++){uint32_t b;memcpy(&b,&v[j],4);cs[j]=id++;P(4u<<16|43u,flt,cs[j],b);}}
 uint32_t sp=0,at=0,c255=0,c128=0;
 if(state){
  if(!uint_){uint_=id++;P(4u<<16|21u,uint_,32u,0u);}
  if(!uvec2){uvec2=id++;P(4u<<16|23u,uvec2,uint_,2u);}
  const uint32_t lo=id++,hi=id++;at=id++;c255=id++;c128=id++;sp=id++;
  P(4u<<16|43u,uint_,lo,(uint32_t)state,4u<<16|43u,uint_,hi,(uint32_t)(state>>32),5u<<16|44u,uvec2,at,lo,hi);
  P(4u<<16|43u,uint_,c255,255u,4u<<16|43u,uint_,c128,128u,4u<<16|32u,sp,5349u,vec);
 }
 in=false;
 for(size_t i=fn;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;
  if(op==54)in=w[i+2]==entry;
  else if(op==56)in=false;
  else if(op==253&&in){
   const uint32_t z=id,t=id+13;id+=36;uint32_t l=t+9,f=c[5],lv=0;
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
   if(level){                                                                     /* P106: f = s s/(1+(s-1) l), l becomes l f */
    const uint32_t q=id;id+=9;lv=id++;
    P(4u<<16|61u,vec,lv,lev);P(5u<<16|81u,flt,q,lv,0u);P(5u<<16|131u,flt,q+1,q,c[5]);P(5u<<16|133u,flt,q+2,q+1,l);P(5u<<16|129u,flt,q+3,q+2,c[5]);
    P(5u<<16|133u,flt,q+4,q,q);P(5u<<16|136u,flt,q+5,q+4,q+3);
    P(5u<<16|190u,boolean,q+6,l,c[6]);P(5u<<16|167u,boolean,q+7,q+6,z+6);         /* l >= 0: false for not a number */
    f=id++;P(6u<<16|169u,flt,f,q+7,q+5,c[5]);P(5u<<16|133u,flt,q+8,l,f);l=q+8;
    if(shadow){                                                                   /* T = 1 - kind g/(l l+qq); f becomes f T, l becomes l T */
     const uint32_t u=id;id+=10;
     P(5u<<16|81u,flt,u,lv,1u);P(5u<<16|141u,flt,u+1,u,cs[0]);P(5u<<16|133u,flt,u+2,u+1,cs[1]);
     P(5u<<16|133u,flt,u+3,l,l);P(5u<<16|129u,flt,u+4,u+3,cs[2]);P(5u<<16|136u,flt,u+5,u+2,u+4);P(5u<<16|131u,flt,u+6,c[5],u+5);
     P(6u<<16|169u,flt,u+7,q+7,u+6,c[5]);P(5u<<16|133u,flt,u+8,f,u+7);P(5u<<16|133u,flt,u+9,l,u+7);f=u+8;l=u+9;
    }
   }
   P(5u<<16|131u,flt,t+10,l,z+9);                                               /* d = l-k */
   P(5u<<16|186u,boolean,t+11,t+10,c[6]);                                         /* d > 0: false for not a number */
   P(5u<<16|167u,boolean,t+22,t+11,z+6);                                          /* and a depth that names a curve */
   P(5u<<16|133u,flt,t+12,t+10,z+11);P(5u<<16|129u,flt,t+13,t+12,c[5]);           /* 1+A d */
   P(5u<<16|136u,flt,t+14,t+10,t+13);P(5u<<16|129u,flt,t+15,t+14,z+9);            /* k+d/(1+A d) */
   P(5u<<16|136u,flt,t+16,t+15,l);P(6u<<16|169u,flt,t+17,t+22,t+16,c[5]);         /* over l, or 1 */
   uint32_t by=t+17;if(level){by=id++;P(5u<<16|133u,flt,by,t+17,f);}
   for(uint32_t j=0;j<3;j++)P(5u<<16|133u,flt,t+18+j,t+1+j,by);
   P(7u<<16|80u,vec,t+21,t+18,t+19,t+20,t+4);P(3u<<16|62u,var,t+21);
   if(state){                                                                     /* one pixel of each 256 x 256 leaves the level */
    const uint32_t u=id;id+=13;
    P(5u<<16|81u,flt,u,z,0u);P(5u<<16|81u,flt,u+1,z,1u);P(4u<<16|109u,uint_,u+2,u);P(4u<<16|109u,uint_,u+3,u+1);
    P(5u<<16|199u,uint_,u+4,u+2,c255);P(5u<<16|199u,uint_,u+5,u+3,c255);P(5u<<16|170u,boolean,u+6,u+4,c128);P(5u<<16|170u,boolean,u+7,u+5,c128);
    P(5u<<16|167u,boolean,u+8,u+6,u+7);P(3u<<16|247u,u+10,0u);P(4u<<16|250u,u+8,u+9,u+10);
    P(2u<<16|248u,u+9);P(4u<<16|124u,sp,u+11,at);P(5u<<16|62u,u+11,lv,2u,16u);P(2u<<16|249u,u+10);P(2u<<16|248u,u+10);
   }
  }
  if(k+(n-i)>cap){free(o);return NULL;}
  COPY(i,i+len);i+=len;
 }
#undef P
#undef COPY
 o[3]=id;*on=k;return o;
}
static inline uint32_t *p103_curve_level(const uint32_t *w,size_t n,uint32_t top,uint32_t replay,bool level,uint64_t state,size_t *on){return p103_curve_shadow(w,n,top,replay,level,state,0,on);}
static inline uint32_t *p103_curve(const uint32_t *w,size_t n,uint32_t top,uint32_t replay,size_t *on){return p103_curve_level(w,n,top,replay,false,0,on);}
/* The host's present pixel shaders: how many words, FNV-1a over the words, the name. */
static const struct{uint32_t n;uint64_t h;const char *what;}p103_known[]={
 {3340,UINT64_C(0xf5c94fe52d51f098),"SGSR 1"},
 {1092,UINT64_C(0x66b3e92cf177c3fa),"FSR 1 RCAS"},
 {3599,UINT64_C(0x8b49027ed433be16),"FSR 1 EASU"},
 {1565,UINT64_C(0x9191f48952b28ff9),"CRT"},
 {119,UINT64_C(0x39a59491ed5e0f07),"turned copy"},
};
static inline uint64_t p103_hash(const uint32_t *w,size_t n){
 uint64_t h=UINT64_C(14695981039346656037);
 for(size_t j=0;j<n;j++){h^=w[j];h*=UINT64_C(1099511628211);}
 return h;
}
static inline const char *p103_present(const uint32_t *w,size_t n){
 for(size_t i=0;i<sizeof p103_known/sizeof *p103_known;i++)if(n==p103_known[i].n&&p103_hash(w,n)==p103_known[i].h)return p103_known[i].what;
 return NULL;
}
/* MC7_FC_LEVEL: percent, 40 to 160; 0 off; anything else the default */
enum{P106_LEVEL=73,P106_SCENE=70,P103_SHADOW=100};
static inline uint32_t p106_level(const char *s){
 if(!s||!*s)return P106_LEVEL;
 char *end;const long v=strtol(s,&end,10);
 if(*end||v<0)return P106_LEVEL;
 return !v?0u:v<40?40u:v>160?160u:(uint32_t)v;
}
/* MC7_FC_SCENE: percent of the level, 40 to 130; 0 as play (100); anything else the default */
static inline uint32_t p106_scene(const char *s){
 if(!s||!*s)return P106_SCENE;
 char *end;const long v=strtol(s,&end,10);
 if(*end||v<0)return P106_SCENE;
 return !v?100u:v<40?40u:v>130?130u:(uint32_t)v;
}
/* MC7_FC_SHADOW: 0 to 100 percent; anything else the default */
static inline uint32_t p103_shadow(const char *s){
 if(!s||!*s)return P103_SHADOW;
 char *end;const long v=strtol(s,&end,10);
 return *end||v<0||v>100?(uint32_t)P103_SHADOW:(uint32_t)v;
}
/* m words of a P106 shader (malloc'd) with the specialisation constants written in by their number: TONE, SCENE, the address; need: which it must have */
static inline uint32_t *p106_fill(const uint32_t *v,size_t m,uint32_t percent,uint32_t scene,uint64_t state,uint32_t need,size_t *on){
 uint32_t *o=malloc(m*4);if(!o)return NULL;
 memcpy(o,v,m*4);
 const float t=(float)percent/100.0f,sc=(float)scene/100.0f;uint32_t val[4]={0,0,(uint32_t)state,(uint32_t)(state>>32)},id[4]={0};unsigned set=0;
 memcpy(&val[0],&t,4);memcpy(&val[1],&sc,4);
 for(size_t i=5;i<m&&o[i]>>16;i+=o[i]>>16){
  if((o[i]&0xffffu)==71&&o[i]>>16==4&&o[i+2]==1&&o[i+3]<4)id[o[i+3]]=o[i+1];
  if((o[i]&0xffffu)==50&&o[i]>>16==4)for(unsigned j=0;j<4;j++)if(id[j]&&id[j]==o[i+2]){o[i+3]=val[j];set|=1u<<j;}
 }
 if(set!=need){free(o);return NULL;}
 *on=m;return o;
}
/* the host's vertex shader w by its exact words: 1 fsr.vert, 2 rot.vert, 0 any other */
static inline int p106_host_vertex(const uint32_t *w,size_t n){
 return n==213&&p103_hash(w,n)==UINT64_C(0x7c6da16f8313935a)?1:n==314&&p103_hash(w,n)==UINT64_C(0x2895c94dc2b9bb6e)?2:0;
}
/* P106's shader for the host's vertex shader w, NULL for any other */
static inline uint32_t *p106_vertex(const uint32_t *w,size_t n,uint32_t percent,uint32_t scene,uint64_t state,size_t *on){
 const int k=percent?p106_host_vertex(w,n):0;
 if(!k)return NULL;
#define P106_USE(x) p106_fill(p106_##x##_spv,sizeof p106_##x##_spv/4,percent,scene,state,state?15u:3u,on)
 return state?k==1?P106_USE(cover_held):P106_USE(turned_held):k==1?P106_USE(cover):P106_USE(turned);
#undef P106_USE
}
/* 190: the same measuring as a compute shader of 108 invocations, which leaves the level at `state`, and the vertex shader that hands it on */
static inline uint32_t *p106_light(uint32_t percent,uint32_t scene,uint64_t state,size_t *on){
 return percent&&state?p106_fill(p106_light_spv,sizeof p106_light_spv/4,percent,scene,state,15u,on):NULL;
}
static inline uint32_t *p106_vertex_seen(const uint32_t *w,size_t n,uint64_t state,size_t *on){
 const int k=state?p106_host_vertex(w,n):0;
 return k==1?p106_fill(p106_cover_seen_spv,sizeof p106_cover_seen_spv/4,0,0,state,12u,on):k==2?p106_fill(p106_turned_seen_spv,sizeof p106_turned_seen_spv/4,0,0,state,12u,on):NULL;
}
#endif
