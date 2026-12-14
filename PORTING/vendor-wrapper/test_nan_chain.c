/* SPDX-License-Identifier: GPL-3.0-or-later
 * 118.40.121: FC 27 runs P66 (mc7_nan_keep.h) and then the P40 fragment
 * output guard (mc7_nan_guard.h) on the same module, in that order
 * (r63_create_shader_inner). Each pair of arguments: a fragment .spv in,
 * the module after both out, for spirv-val.
 * usage: test-nan-chain in.spv out.spv [in.spv out.spv]... */
#include <stdatomic.h>
#include <stdio.h>
#include "mc7_nan_keep.h"
#include "mc7_nan_guard.h"

static uint32_t *read_spv(const char *p,size_t *n){
    FILE *f=fopen(p,"rb");if(!f)return NULL;
    uint32_t *w=NULL;long s=-1;
    if(!fseek(f,0,SEEK_END)&&(s=ftell(f))>=20&&!(s%4)&&!fseek(f,0,SEEK_SET)&&(w=malloc((size_t)s))&&
       fread(w,1,(size_t)s,f)==(size_t)s){fclose(f);*n=(size_t)s/4;return w;}
    free(w);fclose(f);return NULL;
}
int main(int argc,char **argv){
    if(argc<3||!(argc&1)){fprintf(stderr,"usage: test-nan-chain in.spv out.spv...\n");return 2;}
    for(int i=1;i+1<argc;i+=2){
        size_t n=0,kn=0,gn=0;unsigned g=0;struct mc7_nk_stats ks;
        uint32_t *w=read_spv(argv[i],&n);
        if(!w){fprintf(stderr,"%s: unreadable\n",argv[i]);return 1;}
        uint32_t *k=mc7_nk_apply(w,n,&kn,&ks);
        uint32_t *o=k?mc7_nan_guard(k,kn,&gn,&g):NULL;
        if(!k||!o||!g||ks.modes!=ks.entries){fprintf(stderr,"%s: P66 %d, guard %u stores\n",argv[i],k!=NULL,g);return 1;}
        FILE *f=fopen(argv[i+1],"wb");
        if(!f||fwrite(o,4,gn,f)!=gn){fprintf(stderr,"%s: not written\n",argv[i+1]);return 1;}
        fclose(f);
        printf("%s: SignedZeroInfNanPreserve on %u entry points, then %u output stores guarded\n",argv[i],ks.entries,g);
        free(o);free(k);free(w);
    }
    return 0;
}
