/* SPDX-License-Identifier: GPL-3.0-or-later
 * P131 (118.40.203): Sparking! ZERO's temporal filter reads its neighbours from the textures.
 *
 * The largest single step of a fight's frame that is not the scene itself: compute shader 721151ec1561911e, groups of 8x8 over 1280x720, 3.3 ms on average (up to 6.2 in
 * the 202 run). Each group first copies 144 depths and then 100 colours into shared memory, waits for all its lanes at three barriers, and every lane reads five of each
 * back. That is right for the console. A Mali has no memory of its own for it: shared memory is ordinary memory behind the load/store cache, and ARM's advice is not to
 * copy textures there. Here every lane reads its own five depths and five colours, at the places and through the clamps the copies used, with the same arithmetic after
 * it; the copies, their three barriers and 1600 of the 2624 shared bytes go. The last barrier stays: the half-size picture is averaged over it.
 *
 * Only this module, by hash and length; ids are the module's own. test_p131_run.c draws both on a device and compares every bit. Off unless MC7_DB_GATHER=1 (239): stripes over the background in the World Tournament arena went away on the phone with this and P176 off. */
#ifndef MC7_P131_GATHER_H
#define MC7_P131_GATHER_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define P131_WORDS 8897u
#define P131_HASH UINT64_C(0x8196aadde223ed68)
static inline uint64_t p131_hash(const uint32_t *w,size_t n){uint64_t h=UINT64_C(1469598103934665603);for(size_t i=0;i<n;i++){h=(h^w[i])*UINT64_C(0x9E3779B97F4A7C15);h^=h>>29;}return h;}
static inline bool p131_in(uint32_t v,const uint32_t *a,unsigned n){for(unsigned i=0;i<n;i++)if(a[i]==v)return true;return false;}
/* The module with the reads in place of the copies, or NULL. To be freed. */
static inline uint32_t *p131_direct(const uint32_t *w,size_t n,size_t *on){
 enum{UINT=1,FLOAT=4,VEC4=5,INT=6,IMAGE=33,SAMPLED=34,VEC2=542,IVEC2=1915,UPTR=1761,GLSL=1785,HELP=65,                                              /* types, the instruction set, the function that scales a place */
  C1=27,C4=23,C5=19,DEPTH=37,COLOUR=43,I0=1670,I1=1675,I2=1862,I3=1687,I4=1891,I8=1760,F0=1788,F1=1923,FH=1874,F512=1921,F2=2263,FM2=1782,
  LX=1691,LY=1686,DX=1791,DY=1813,CX=2214,CY=2172,EXPO=2919,SIZE=28};
 static const uint32_t stores[]={2022,2034,2051,2062,2983,2993,3003,3013,3157,3168,3179,3190};                                                       /* the access chains the copies store through */
 static const uint32_t depth[5]={2108,2122,2140,2161,2183};                                                                                          /* loads: up left, up right, down left, down right, middle */
 static const uint32_t colour[5][4]={{3306,3317,3328,0},{3358,3369,3380,0},{3410,3421,3432,0},{3478,3489,3500,3511},{3522,3532,3542,0}};             /* middle, left, up, right (with its weight), down */
 static const uint8_t at[5][2]={{1,1},{0,1},{1,0},{2,1},{1,2}};
 static const uint32_t shift[]={4018,4029,4040,4051,4068,4079,4090,4101,4116,4127,4138,4149,4160,4171,4182,4193};                                    /* byte offsets of what stays in shared memory */
 *on=0;if(n!=P131_WORDS||w[0]!=0x07230203u||p131_hash(w,n)!=P131_HASH)return NULL;
 uint32_t *o=malloc((n+1024)*4);if(!o)return NULL;
 size_t k=0;uint32_t id=w[3],dv[5]={0},cv[5][4]={{0}};unsigned bars=0,gone=0,put=0;
#define P131_E(...) do{const uint32_t v_[]={__VA_ARGS__};o[k++]=(uint32_t)(sizeof v_/4)<<16|v_[0];memcpy(o+k,v_+1,sizeof v_-4);k+=sizeof v_/4-1;}while(0)
#define P131_C(r,b,i,j) const uint32_t r##p=id++,r=id++;P131_E(65,UPTR,r##p,b,I0,i,j);P131_E(61,FLOAT,r,r##p)
 memcpy(o,w,20);k=5;
 for(size_t i=5;i<n;){
  const uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
  if(!len||len>n-i){free(o);return NULL;}
  if(op==62&&p131_in(a[0],stores,12)){gone++;i+=len;continue;}
  if(op==43&&a[1]==SIZE){P131_E(43,UINT,SIZE,256);put++;i+=len;continue;}
  if(op==43&&p131_in(a[1],shift,16)){P131_E(43,INT,a[1],a[2]-1600u);put++;i+=len;continue;}
  if(op==224&&bars<3){
   bars++;i+=len;
   if(bars==1){                                                                                                                                     /* the depths: gathers whose first texel is the one wanted, as the copies' were for theirs */
    P131_C(sx,C5,I4,I2);P131_C(sy,C5,I4,I3);
    const uint32_t s=id++,m=id++,q=id++;P131_E(61,SAMPLED,s,DEPTH);P131_E(100,IMAGE,m,s);P131_E(103,IVEC2,q,m,I0);
    uint32_t nudge[2],uv[2][3];
    for(unsigned j=0;j<2;j++){const uint32_t e=id++,f=id++,t=id++;nudge[j]=id++;P131_E(81,INT,e,q,j);P131_E(111,FLOAT,f,e);P131_E(133,FLOAT,t,f,F512);P131_E(136,FLOAT,nudge[j],F1,t);}
    for(unsigned j=0;j<2;j++)for(unsigned t=0;t<3;t++){                                                                                             /* 0, 2 and 4 texels from the copy's first */
     static const uint32_t by[3]={I0,I2,I4};const uint32_t b=id++,c=id++,d=id++,u=id++,f=id++,h=id++,g=id++;uv[j][t]=id++;
     P131_E(124,INT,b,j?DY:DX);P131_E(128,INT,c,b,j?LY:LX);P131_E(128,INT,d,c,by[t]);P131_E(124,UINT,u,d);P131_E(112,FLOAT,f,u);P131_E(129,FLOAT,h,f,FH);P131_E(133,FLOAT,g,h,j?sy:sx);P131_E(129,FLOAT,uv[j][t],g,nudge[j]);}
    static const uint8_t to[5][2]={{0,0},{2,0},{0,2},{2,2},{1,1}};
    for(unsigned t=0;t<5;t++){const uint32_t v=id++,g=id++;dv[t]=id++;P131_E(80,VEC2,v,uv[0][to[t][0]],uv[1][to[t][1]]);P131_E(96,VEC4,g,s,v,I0);P131_E(81,FLOAT,dv[t],g,3);}
   }else if(bars==3){                                                                                                                               /* the colours: clamped and scaled as the copies', then the same luma and chroma */
    P131_C(x0,C4,I1,I0);P131_C(y0,C4,I1,I1);P131_C(x1,C4,I2,I0);P131_C(y1,C4,I2,I1);P131_C(one,C1,I0,I1);
    const uint32_t lo[2]={x0,y0},hi[2]={x1,y1};uint32_t place[2][3];
    for(unsigned j=0;j<2;j++){
     const uint32_t l=id++,h=id++,b=id++,c=id++;P131_E(124,INT,l,lo[j]);P131_E(124,INT,h,hi[j]);P131_E(124,INT,b,j?CY:CX);P131_E(128,INT,c,b,j?LY:LX);
     for(unsigned t=0;t<3;t++){static const uint32_t by[3]={I0,I1,I2};const uint32_t d=id++,e=id++,f=id++;place[j][t]=id++;
      P131_E(128,INT,d,c,by[t]);P131_E(12,INT,e,GLSL,39,d,h);P131_E(12,INT,f,GLSL,42,e,l);P131_E(57,INT,place[j][t],HELP,f,I3);}
    }
    const uint32_t s=id++,m=id++;P131_E(61,SAMPLED,s,COLOUR);P131_E(100,IMAGE,m,s);
    for(unsigned t=0;t<5;t++){
     const uint32_t v=id++,x=id++,r=id++,g=id++,b=id++,y=id++,dr=id++,z=id++,nr=id++,nb=id++,gr=id++;for(unsigned j=0;j<3;j++)cv[t][j]=id++;
     P131_E(80,IVEC2,v,place[0][at[t][0]],place[1][at[t][1]]);P131_E(95,VEC4,x,m,v,2,I0);P131_E(81,FLOAT,r,x,0);P131_E(81,FLOAT,g,x,1);P131_E(81,FLOAT,b,x,2);
     P131_E(12,FLOAT,y,GLSL,50,g,F2,r);P131_E(129,FLOAT,cv[t][0],b,y);
     P131_E(133,FLOAT,dr,r,F2);P131_E(12,FLOAT,z,GLSL,50,F0,g,dr);P131_E(12,FLOAT,cv[t][1],GLSL,50,b,FM2,z);
     P131_E(127,FLOAT,nr,r);P131_E(12,FLOAT,gr,GLSL,50,g,F2,nr);P131_E(127,FLOAT,nb,b);P131_E(129,FLOAT,cv[t][2],nb,gr);
     if(colour[t][3]){const uint32_t c=id++;cv[t][3]=id++;P131_E(12,FLOAT,c,GLSL,50,EXPO,cv[t][0],one);P131_E(136,FLOAT,cv[t][3],F1,c);}
    }
   }
   continue;
  }
  if(op==61&&len==4&&a[0]==UINT){                                                                                                                   /* a load of a copy: the value itself */
   uint32_t v=0;for(unsigned t=0;t<5&&!v;t++){if(depth[t]==a[1])v=dv[t];for(unsigned j=0;j<4&&!v;j++)if(colour[t][j]==a[1])v=cv[t][j];}
   if(v){P131_E(124,UINT,a[1],v);put++;i+=len;continue;}
  }
  memcpy(o+k,w+i,len*4);k+=len;i+=len;
 }
#undef P131_C
#undef P131_E
 if(bars!=3||gone!=12||put!=17+21||k>n+1024){free(o);return NULL;}
 o[3]=id;*on=k;return o;
}
#endif
