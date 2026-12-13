// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include "mc7_cv2_light.h"

static void test(uint64_t h,size_t bytes){
    uint32_t *w=calloc(1,bytes);
    unsigned b=cv2_light_bound(h,bytes);
    assert(b && !cv2_light_bound(h,bytes+4));
    uint32_t fixture[]={0x07230203,0x10300,0,b,0,
        4<<16|43,4,4562,0x3f800000,4<<16|43,4,5009,0xbf000000,
        8<<16|12,4,10459,4267,50,1,2,3,
        8<<16|12,4,10463,4267,50,1,2,3,
        8<<16|12,4,10467,4267,50,1,2,3,
        3<<16|62,10469,10459,3<<16|62,10471,10463,
        3<<16|62,10473,10467,3<<16|62,10475,4562};
    memcpy(w,fixture,sizeof fixture);
    for(size_t i=sizeof fixture/4;i<bytes/4;i++)w[i]=1u<<16;
    size_t n=0;
    uint32_t *p=cv2_light_apply(w,bytes,h,&n);
    assert(p && n==bytes+236 && p[3]==b+10 && !memcmp(w,fixture,sizeof fixture));
    for(unsigned i=0;i<3;i++)assert(p[39+59+i*3]==b+7+i);
    assert(p[48+59]==4562);
    free(p);
    w[39]++;
    assert(!cv2_light_apply(w,bytes,h,&n));
    free(w);
}
int main(void){
    test(UINT64_C(0x2301691ee9a5d042),83104);
    test(UINT64_C(0xd2751b4976d37540),83232);
    puts("CV2P2 lighting variants, alpha, input isolation and rejection PASS");
}
