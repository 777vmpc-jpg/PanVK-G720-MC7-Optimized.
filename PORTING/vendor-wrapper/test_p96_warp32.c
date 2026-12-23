/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include "mc7_p96_warp32.h"
/* test_p96_warp32 <in.spv> <out.spv>: exit 0 made, 1 refused.
 * test_p96_warp32 --fuzz <in.spv>...: damaged modules never touch memory they should not (run with ASan). */
static uint32_t *load(const char *p,size_t *n){
 FILE *f=fopen(p,"rb");if(!f)exit(9);
 fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);
 if(!w||fread(w,4,*n,f)!=*n)exit(9);
 fclose(f);return w;
}
static int fuzz(int c,char **v){
 unsigned long made=0,refused=0;uint32_t s=77;
#define R() (s=s*1664525u+1013904223u,s>>8)
 for(int a=0;a<c;a++){
  size_t n;uint32_t *w=load(v[a],&n);
  for(int r=0;r<3000;r++){
   const size_t m=r%5?n:R()%n;size_t on;uint32_t add;const char *why;
   uint32_t *y=malloc(m*4+1);if(!y)return 9;
   memcpy(y,w,m*4);
   for(int k=0;m&&k<1+r%4;k++){
    const size_t at=R()%m;const uint32_t how=R()&3,x=R();
    y[at]=how==0?x:how==1?y[at]^1u<<(x&31):how==2?x%w[3]:w[x%n];
   }
   uint32_t *o=p96_warp(y,m,&on,0,&add,&why);if(o)made++;else refused++;
   if(!o!=(why!=NULL))return 8;
   free(o);free(y);
  }
  free(w);
 }
 printf("P96 fuzz: %lu made, %lu refused\n",made,refused);return 0;
}
int main(int c,char **v){
 if(c>2&&!strcmp(v[1],"--fuzz"))return fuzz(c-2,v+2);
 if(c!=3)return 9;
 size_t n,on;uint32_t add;const char *why,*w2;uint32_t *w=load(v[1],&n),*o=p96_warp(w,n,&on,0,&add,&why);
 if(!o){free(w);printf("refused: %s\n",why);return 1;}
 /* the limit counts what the module already uses; a rewritten module has nothing left to rewrite */
 size_t zn;uint32_t za;uint32_t *z=p96_warp(w,n,&zn,32768u-add+1u,&za,&w2);if(z)return 8;
 z=p96_warp(o,on,&zn,0,&za,&w2);if(z||strcmp(w2,"no subgroup operation"))return 8;
 FILE *f=fopen(v[2],"wb");if(!f||fwrite(o,4,on,f)!=on||fclose(f))return 9;
 printf("made: +%u bytes shared\n",add);free(w);free(o);return 0;
}
