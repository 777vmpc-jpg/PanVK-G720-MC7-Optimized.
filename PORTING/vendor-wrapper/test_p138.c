/* SPDX-License-Identifier: GPL-3.0-or-later
 * P138 (118.40.207). argv: pixel.spv out.spv [more modules]. The texture reads lose the test in front, the light's stays, other stages and broken modules are left
 * as they are; out.spv goes to spirv-val. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_p138_coords.h"
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);assert(w&&fread(w,4,*n,f)==*n);fclose(f);return w;}
static unsigned count(const uint32_t *w,size_t n,uint32_t op){unsigned k=0;for(size_t i=5;i<n;i+=w[i]>>16)k+=(w[i]&65535u)==op;return k;}
static void coords(int c,char **v){
    size_t n;unsigned r;uint32_t *w=load(v[1],&n),*was=malloc(n*4),*o;memcpy(was,w,n*4);
    o=p138_coords(w,n,&r);assert(o&&r==3&&!memcmp(w,was,n*4));      /* the read whose place is put together from two tested numbers stays */
    unsigned diff=0;for(size_t i=0;i<n;i++)diff+=o[i]!=w[i];
    assert(diff==3&&count(o,n,P138_SELECT)==count(w,n,P138_SELECT));
    FILE *f=fopen(v[2],"wb");assert(f&&fwrite(o,4,n,f)==n);fclose(f);
    unsigned again;uint32_t *b=p138_coords(o,n,&again);assert(!b&&!again);free(o);
    for(size_t i=5;i<n;i+=w[i]>>16)if((w[i]&65535u)==P138_ENTRY){w[i+1]=5;o=p138_coords(w,n,&r);assert(!o&&!r);w[i+1]=4;}
    for(size_t k=0;k<n;k++){uint32_t *s=malloc(k?k*4:4);memcpy(s,w,k*4);free(p138_coords(s,k,&r));free(s);}   /* cut short anywhere: never outside it */
    srand(1);for(int t=0;t<20000;t++){memcpy(was,w,n*4);for(int j=0;j<4;j++)was[5+(size_t)rand()%(n-5)]=(uint32_t)rand();free(p138_coords(was,n,&r));}
    assert(!p138_coords(NULL,9,&r)&&!p138_coords(w,3,&r));free(w);free(was);
    for(int i=3;i<c;i++){w=load(v[i],&n);o=p138_coords(w,n,&r);assert(!o&&!r);free(w);}
}
int main(int c,char **v){assert(c>2);coords(c,v);puts("P138 PASS");return 0;}
