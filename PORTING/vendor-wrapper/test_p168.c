/* SPDX-License-Identifier: GPL-3.0-or-later
 * P168 (118.40.228). argv: a pixel shader, a short one, out-prefix. Writes it as it was (0) and as P168 leaves it (1), for check_p168.py; a short one, a vertex shader's stage and
 * words cut short stay as they are. "bad": the first row begins one number too far, which the check must find. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mc7_p168_pixel_rows.h"
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);assert(w&&fread(w,4,*n,f)==*n);fclose(f);return w;}
static void save(const char *a,const char *b,const uint32_t *w,size_t n){char p[600];snprintf(p,sizeof p,"%s%s",a,b);FILE *f=fopen(p,"wb");assert(f&&fwrite(w,4,n,f)==n);fclose(f);}
int main(int c,char **v){
    if(c<4)return 2;
    size_t n,on;unsigned uses,rows;uint32_t *w=load(v[1],&n),*o=p168_pixel(w,n,&on,&uses,&rows);
    printf("%zu words, %u reads in %u rows\n",n,uses,rows);assert(o&&n>=P168_LEAST&&uses>=16&&rows>=4&&rows*3<=uses);
    save(v[3],"0.a.spv",w,n);save(v[3],"0.b.spv",o,on);
    size_t s;uint32_t *q=load(v[2],&s);assert(s<P168_LEAST&&!p168_pixel(q,s,&on,&uses,&rows)&&!on);free(q);
    for(size_t k=0;k<n;k+=1+n/997){uint32_t *x=malloc(k*4+4);memcpy(x,w,k*4);free(p168_pixel(x,k,&on,&uses,&rows));free(x);}       /* never reads past the end */
    free(o);o=p168_pixel(w,n,&on,&uses,&rows);uint32_t one=0;
    for(size_t i=5;i<on;i+=o[i]>>16)if((o[i]&65535u)==43&&o[i]>>16==4&&o[i+3]==1)one=o[i+2];
    for(size_t i=5;i<on;i+=o[i]>>16)if((o[i]&65535u)==130&&o[i+2]>=w[3]){assert(one);o[i+4]=one;break;}
    save(v[3],"bad.a.spv",w,n);save(v[3],"bad.b.spv",o,on);free(o);free(w);puts("P168 PASS");return 0;
}
