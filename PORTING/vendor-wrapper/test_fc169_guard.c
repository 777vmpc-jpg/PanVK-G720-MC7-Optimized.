/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <assert.h>
#include "mc7_fc169_half.h"
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    assert(fseek(f,0,SEEK_END)==0);long len=ftell(f);assert(len>=20&&!(len%4));rewind(f);
    uint32_t *w=malloc((size_t)len);assert(w&&fread(w,1,(size_t)len,f)==(size_t)len);fclose(f);
    size_t out=0;unsigned held=0,sites=0;
    assert(!fc169_target(w,(size_t)len/4));
    assert(!fc169_half_hold(w,(size_t)len/4,&out,&held,&sites,false));
    uint32_t *o=fc169_half_hold_impl(w,(size_t)len/4,&out,&held,&sites,false);
    assert(o&&held==1&&sites==1);
    unsigned thresholds=0;
    for(size_t i=5;i<out;){unsigned n=o[i]>>16;assert(n&&n<=out-i);
        if((o[i]&65535)==43&&n==4&&o[i+2]>=w[3]&&o[i+3]==0x477fe000u)thresholds++;
        i+=n;}
    assert(thresholds==1);
    f=fopen(argv[2],"wb");assert(f&&fwrite(o,4,out,f)==out);fclose(f);
    free(o);free(w);puts("PASS exact gate rejects generic shader; injected FP16 threshold verified");
}
