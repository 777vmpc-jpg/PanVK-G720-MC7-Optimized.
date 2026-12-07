#include <assert.h>
#include <stdio.h>
#include "mc7_nc8_dual.h"
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));long bytes=ftell(f);assert(bytes>=20&&bytes%4==0);
    rewind(f);uint32_t *w=malloc((size_t)bytes);assert(w);
    assert(fread(w,1,(size_t)bytes,f)==(size_t)bytes);fclose(f);
    size_t n=0;uint32_t *o=mc7_nc8_dual_words(w,(size_t)bytes/4,&n);
    assert(o&&n==(size_t)bytes/4+4);
    size_t again=0;assert(!mc7_nc8_dual_words(o,n,&again));
    assert(!mc7_nc8_dual_words(w,4,&again));
    assert(mc7_nc8_target(UINT64_C(0x447b673fb63da36f)));
    assert(!mc7_nc8_target(UINT64_C(1)));
    f=fopen(argv[2],"wb");assert(f);assert(fwrite(o,4,n,f)==n);assert(!fclose(f));
    free(o);free(w);return 0;
}
