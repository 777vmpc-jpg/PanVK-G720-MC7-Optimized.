/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_w15.h"
#include <assert.h>
#include <stdio.h>
#define OP(len,op) (((len)<<16)|(op))
int main(void) {
    assert(mc7_w15_kind(UINT64_C(0xae0a1fd1ce19781f),17704)==1);
    assert(!mc7_w15_kind(UINT64_C(0xae0a1fd1ce19781f),17700));
    assert(mc7_w15_kind(UINT64_C(0x889645e1a96896d7),51928)==2);
    assert(!mc7_w15_kind(0,51928));
    /* Synthetic instruction slices, no game assets. */
    uint32_t w[512]={0,0,0,0,0,OP(3,41),61,1075,OP(3,41),61,2199};
    size_t i=11;
    const unsigned ids[]={1296,1465,1629,1789},bins[]={1249,1427,1585,1726};
    for(unsigned k=0;k<4;k++){
        uint32_t pair[]={OP(5,170),61,ids[k],0,0,OP(4,250),k==3?1811:ids[k],33,44};
        memcpy(w+i,pair,sizeof pair);i+=9;
    }
    for(unsigned k=0;k<2;k++){w[i]=OP(4,224);i+=4;}
    for(unsigned k=0;k<10;k++){w[i]=OP(7,234);i+=7;}
    assert(!mc7_w15_bins(w,i-1));
    assert(w[8]==OP(3,42));
    w[8]=OP(3,41);
    for(unsigned k=0;k<4;k++)w[17+9*k]=k==3?1811:ids[k];
    assert(mc7_w15_bins(w,i));
    for(unsigned k=0;k<4;k++){
        assert(w[14+9*k]==bins[k] && w[15+9*k]==894);
        assert(w[17+9*k]==(k==3?1075u:2199u));
    }
    uint32_t f[512]={0,0,0,0,0,OP(4,71),46,33,262,OP(4,43),4,1961,0},out[526];
    i=13;
    for(unsigned k=0;k<28;k++){
        uint32_t sample[]={OP(4,61),43,100+k,k<14?46u:52u,OP(7,89),4,200+k,100+k,9,10,0};
        memcpy(f+i,sample,sizeof sample);i+=11;
    }
    assert(!mc7_w15_depth(f,i-1,out));
    assert(mc7_w15_depth(f,i,out)==i+14);
    for(unsigned k=0;k<14;k++){
        assert(out[17+k*12]==OP(8,90) && out[22+k*12]==10 && out[24+k*12]==1961);
    }
    assert(!memcmp(out+13+14*12,f+13+14*11,14*11*4));
    f[8]=261;
    assert(!mc7_w15_depth(f,i,out));
    puts("W15 histogram atomic paths, D16 scope and rejection tests PASS");
}
