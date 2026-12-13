/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <assert.h>
#include "mc7_nan_guard.h"
#include "mc7_nan_hold.h"
#include "mc7_nan_bits.h"

static void save(const char *path,uint32_t *words,size_t count){
    assert(words);
    FILE *out=fopen(path,"wb");
    assert(out&&fwrite(words,4,count,out)==count);
    assert(!fclose(out));free(words);
}
int main(int argc,char **argv){
    assert(argc==7);
    FILE *in=fopen(argv[1],"rb");assert(in);
    static uint32_t w[1<<18];size_t n=fread(w,4,sizeof(w)/4,in);
    assert(feof(in));fclose(in);
    size_t h=0,g=0,b=0;unsigned held=0,sites=0,guarded=0,rewrites=0;
    unsigned want=(unsigned)atoi(argv[2]),lanes=(unsigned)atoi(argv[3]);
    uint32_t *legacy=mc7_nan_guard(w,n,&g,&guarded);assert(legacy&&guarded==want);free(legacy);
    uint32_t *hold=mc7_nan_hold_lanes(w,n,&h,&held,&sites,true,lanes);
    uint32_t *guard=mc7_nan_guard_ex(w,n,&g,&guarded,true);
    assert(held==want&&guarded==want&&sites==1);
    uint32_t *bits=mc7_nan_bits(guard,g,&b,&rewrites);
    assert(bits&&rewrites==want*2);save(argv[6],bits,b);
    save(argv[4],hold,h);save(argv[5],guard,g);
    return 0;
}
