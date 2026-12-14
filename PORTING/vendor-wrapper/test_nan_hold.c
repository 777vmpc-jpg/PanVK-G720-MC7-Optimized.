/* SPDX-License-Identifier: GPL-3.0-or-later
 * P68 (118.40.122): test-nan-hold in.spv out.spv held returns: the module after P66 (mc7_nan_keep.h) and the NaN hold
 * (mc7_nan_hold.h), in the order the bridge makes them for a pipeline with 32-bit float colour targets; CI runs spirv-val on out.spv.
 * Fails unless `held` outputs and `returns` returns were taken. */
#include <stdatomic.h>
#include <stdio.h>
#include "mc7_nan_keep.h"
#include "mc7_nan_hold.h"

static uint32_t *read_spv(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f)return NULL;
    uint32_t *w=NULL;long s=-1;
    if(!fseek(f,0,SEEK_END)&&(s=ftell(f))>=20&&!(s%4)&&!fseek(f,0,SEEK_SET)&&(w=malloc((size_t)s))&&
       fread(w,1,(size_t)s,f)==(size_t)s){fclose(f);*n=(size_t)s/4;return w;}
    free(w);fclose(f);return NULL;
}
int main(int argc,char **argv){
    if(argc!=5){fprintf(stderr,"usage: test-nan-hold in.spv out.spv held returns\n");return 2;}
    size_t n=0,kn=0,hn=0;unsigned h=0,s=0;struct mc7_nk_stats ks;
    uint32_t *w=read_spv(argv[1],&n);
    if(!w){fprintf(stderr,"%s: unreadable\n",argv[1]);return 1;}
    uint32_t *k=mc7_nk_apply(w,n,&kn,&ks);
    if(!k){fprintf(stderr,"%s: P66 left it\n",argv[1]);return 1;}
    uint32_t *o=mc7_nan_hold(k,kn,&hn,&h,&s);
    if(!o||h!=(unsigned)atoi(argv[3])||s!=(unsigned)atoi(argv[4])){fprintf(stderr,"%s: hold %d, %u outputs, %u returns\n",argv[1],o!=NULL,h,s);return 1;}
    /* The new hold must not add float NaN tests; integer comparisons
     * are independent of the vendor's float optimizer. */
    unsigned before=0,after=0,gt0=0,gt1=0;
    for(size_t i=5;i<kn;i+=k[i]>>16){before+=(k[i]&65535u)==NH_OpIsNan;gt0+=(k[i]&65535u)==NH_OpUGreaterThan;}
    for(size_t i=5;i<hn;i+=o[i]>>16){after+=(o[i]&65535u)==NH_OpIsNan;gt1+=(o[i]&65535u)==NH_OpUGreaterThan;}
    if(before!=after||gt1-gt0!=h*s){fprintf(stderr,"integer hold check failed\n");return 1;}
    /* the module as made, without P66, takes it the same way */
    size_t hn2=0;unsigned h2=0,s2=0;uint32_t *o2=mc7_nan_hold(w,n,&hn2,&h2,&s2);
    if(!o2||h2!=h||s2!=s){fprintf(stderr,"without P66: %u outputs, %u returns\n",h2,s2);return 1;}
    free(o2);
    /* not a module, or no fragment entry point: left alone */
    uint32_t bad[6]={0x07230203u,0x10000,0,10,0,0};
    if(mc7_nan_hold(bad,6,&hn2,&h2,&s2)){fprintf(stderr,"a module of nothing was taken\n");return 1;}
    FILE *f=fopen(argv[2],"wb");
    if(!f||fwrite(o,4,hn,f)!=hn){fprintf(stderr,"%s: not written\n",argv[2]);return 1;}
    fclose(f);
    printf("NaN hold: %u outputs checked before %u returns, %zu -> %zu words\n",h,s,n,hn);
    free(o);free(k);free(w);
    return 0;
}
