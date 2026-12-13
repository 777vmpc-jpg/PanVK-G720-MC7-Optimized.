/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_w16.h"
#include <assert.h>
#include <stdio.h>
#define OP(n,o) (((n)<<16)|(o))
#define LEN(a) (sizeof(a)/sizeof(*(a)))

static void tile(void) {
    uint32_t w[]={0,0,0,0,0,OP(3,62),954,936,OP(2,248),955,
        OP(7,239),1,1024,1019,1022,1023,1021,OP(7,239),1,1085,1083,1022,1023,1072,
        OP(4,224),1089,1089,1090,OP(4,224),1089,1089,1090,
        OP(4,61),1,2172,2171,OP(9,230),1,2193,2188,1022,1023,1023,2192,2190};
    uint32_t out[LEN(w)+6];
    assert(mc7_w16_tile(w,LEN(w),out)==LEN(out));
    assert(out[10]==OP(4,224) && out[11]==1089 && out[13]==1090 && out[14]==OP(7,239));
    assert(out[36]==OP(6,227) && out[39]==2171 && out[42]==OP(9,230));
    assert(!mc7_w16_tile(w,LEN(w)-1,out));
    w[6]=953;
    assert(!mc7_w16_tile(w,LEN(w),out));
}

static void reduce(unsigned b) {
    unsigned start=b?3052:2104, depth=start-2, scope=b?5419:3569;
    unsigned lo=b?3117:2170, hi=lo+4, pred=b?3010:2074, bound=b?7556:5335;
    uint32_t w[160]={0,0,0,bound,0,OP(2,17),1,OP(4,43),1,scope,3,OP(4,124),6,start,depth};
    uint32_t out[188]={0};
    size_t j=15;
    for(unsigned i=0;i<9;i++){
        uint32_t call[]={OP(8,57),6,60+i,69,start,11,22,33};
        memcpy(w+j,call,sizeof call);j+=LEN(call);
    }
    uint32_t tail[]={OP(7,12),1,lo,22,38,31,32,OP(7,12),1,hi,22,41,33,34,
        OP(4,250),pred,91,92,OP(7,237),1,101,31,32,33,lo,
        OP(4,250),pred,93,94,OP(7,239),1,102,34,32,33,hi};
    memcpy(w+j,tail,sizeof tail);j+=LEN(tail);
    assert(mc7_w16_reduce(w,j,out,b)==57);
    assert(out[3]==bound+1 && out[6]==61 && out[8]==63);
    assert(out[19]==OP(6,354) && out[21]==lo && out[22]==scope && out[24]==start+3);
    assert(out[25]==OP(6,357) && out[27]==hi && out[30]==start+3);
    assert(out[31]==OP(4,333) && out[33]==bound && out[36]==bound && out[47]==bound);
    assert(!mc7_w16_reduce(w,j-1,out,b));
    w[10]=2;
    assert(!mc7_w16_reduce(w,j,out,b));
}

static void shadow(void) {
    const struct mc7_w16_rule *r=mc7_w16_find(UINT64_C(0x186b253f31680e66),75256);
    assert(r && !mc7_w16_find(r->hash,75252) && !mc7_w16_find(0,r->bytes));
    uint32_t w[]={0,0,0,0,0,OP(4,43),4,4129,0,OP(4,71),64,34,0,OP(4,71),64,33,270,
        OP(4,61),42,90,64,OP(7,89),4,100,90,11,12,0,
        OP(4,61),42,91,64,OP(7,89),4,101,91,13,14,0};
    uint32_t out[LEN(w)+2];
    assert(mc7_w16_shadow(w,LEN(w),out,r)==LEN(out));
    assert(out[21]==OP(8,90) && out[26]==12 && out[27]==2 && out[28]==4129);
    assert(out[33]==OP(8,90) && out[38]==14 && out[40]==4129);
    w[20]=63;
    assert(!mc7_w16_shadow(w,LEN(w),out,r));
}
int main(void) {
    uint32_t w[42608/4]={0x07230203u,0x00010300u};
    size_t bytes=0;
    assert(!mc7_w16_apply(w,sizeof w,UINT64_C(0xed8b78eb8202f73e),0,&bytes));
    assert(!mc7_w16_apply(w,sizeof w,UINT64_C(0xed8b78eb8202f73e),1,&bytes));
    assert(!bytes);
    tile(); reduce(0); reduce(1); shadow();
    puts("W16 tiled lighting synchronization, subgroup extrema and shadow scope PASS");
}
