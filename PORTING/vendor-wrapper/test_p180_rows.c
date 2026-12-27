/* SPDX-License-Identifier: GPL-3.0-or-later */
#define main crowd_reference_test
#include "test_tbuf_mirror.c"
#undef main
#include <assert.h>
int main(void){
    const uint64_t row=MC7_TM_ROW*8ull,unit=MC7_TM_MIN;
    uint8_t token=0;
    struct mc7_tm_img im={.rows=24,.bpt=8,.base=&token,.sbuf=1,.sn=row*24};
    mc7_tm_span(&im,2,2);mc7_tm_span(&im,6,2);mc7_tm_span(&im,4,2);
    mc7_tm_span(&im,2,2);mc7_tm_span(&im,3,4);
    assert(im.nsp==1&&im.spio[0]==2*row&&im.spn[0]==6*row);
    mc7_tm_span(&im,23,4);
    assert(im.nsp==2&&im.spio[1]==23*row&&im.spn[1]==row);
    unsigned yes=0,no=0;
    for(unsigned x=0;x<24;x++)for(unsigned y=0;y<24;y++)
    for(unsigned len=1;len<=8;len++)for(unsigned len2=1;len2<=8;len2++){
        struct mc7_tm_range a={4,(x+3)*unit,x*unit,len*unit,0};
        const struct mc7_tm_range b={4,(y+3)*unit,y*unit,len2*unit,0};
        const bool join=mc7_tm_join(&a,&b);
        assert(join==(x+len>=y&&y+len2>=x));
        if(!join){no++;continue;}
        yes++;
        assert(a.boff==a.io+3*unit&&check_regions(a.boff,a.io,a.n,8,24,0));
        for(unsigned r=0;r<32;r++){
            bool want=(r>=x&&r<x+len)||(r>=y&&r<y+len2);
            assert(want==(r*unit>=a.io&&r*unit<a.io+a.n));
        }
    }
    struct mc7_tm_range a={1,0,0,unit*2,0},b=a;
    b.buf=2;assert(!mc7_tm_join(&a,&b));
    b=a;b.once=1;assert(!mc7_tm_join(&a,&b));
    b=a;b.boff++;assert(!mc7_tm_join(&a,&b));
    b=a;b.io=UINT64_MAX-unit;assert(!mc7_tm_join(&a,&b));
    printf("P180 exact row unions %u, gaps kept %u, owner and overflow guards PASS\n",yes,no);
    return 0;
}
