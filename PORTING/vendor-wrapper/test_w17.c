/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_w17.h"
#include <assert.h>
#include <stdio.h>
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    uint32_t w[4096],out[4096+51];
    size_t n=fread(w,4,4096,f);assert(feof(f));fclose(f);
    size_t m=mc7_w17_reduce(w,n,out);
    assert(m==n+51 && out[3]==w[3]+9);
    unsigned less=0,positive=0,ret=0;
    for(size_t i=5;i<m;){
        unsigned len=out[i]>>16,op=out[i]&65535;
        assert(len&&len<=m-i);
        if(op==176){assert(len==5&&out[i+4]==269);less++;}
        if(op==173){assert(len==5&&out[i+3]==559&&out[i+4]==252);positive++;}
        if(op==253)ret++;
        i+=len;
    }
    assert(less==2&&positive==1&&ret==4);
    assert(mc7_w17_kind(UINT64_C(0x926ec04cccbe0954),6236));
    assert(!mc7_w17_kind(UINT64_C(0x926ec04cccbe0954),6232));
    f=fopen(argv[2],"wb");assert(f);
    /* Rebuild after the negative test. */
    assert(mc7_w17_reduce(w,n,out)==m);
    assert(fwrite(out,4,m,f)==m);assert(!fclose(f));
    for(size_t i=5;i<n;){
        unsigned len=w[i]>>16;
        if(w[i]==((4u<<16)|61u)&&w[i+2]==452){w[i+2]=453;break;}
        i+=len;
    }
    assert(!mc7_w17_reduce(w,n,out));
    puts("W17 exposure scan bounds, positive denominator and signature checks PASS");
}
