// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include "mc7_cv2_light.h"

static void test(uint64_t h,size_t bytes){
    const struct cv3_curve *v=cv3_find(h,bytes);
    assert(v && !cv3_find(h,bytes+4));
    uint32_t *w=calloc(1,bytes);
    uint32_t fixture[]={0x07230203,0x10300,0,v->bound,0,
        4<<16|43,4,v->one,0x3f800000,5<<16|54,35,37,0,36,
        7<<16|95,5,391,390,389,2,364,7<<16|95,5,418,417,416,2,364,
        5<<16|65,884,v->ptr,34,364,
        3<<16|62,v->ptr,v->rgb[0],3<<16|62,v->ptr+2,v->rgb[1],
        3<<16|62,v->ptr+4,v->rgb[2],3<<16|62,v->ptr+7,v->one};
    memcpy(w,fixture,sizeof fixture);
    for(size_t i=sizeof fixture/4;i<bytes/4;i++)w[i]=1u<<16;
    size_t n=0;
    uint32_t *p=cv2_light_apply(w,bytes,h,&n);
    assert(p && n==bytes+240 && p[3]==v->bound+11 && !memcmp(w,fixture,sizeof fixture));
    assert(p[12]==0x3f000000);
    for(unsigned i=0;i<3;i++)assert(p[35+60+i*3]==v->bound+8+i);
    assert(p[44+60]==v->one);
    free(p);
    w[35]++;
    assert(!cv2_light_apply(w,bytes,h,&n));
    free(w);
}
int main(void){
    test(UINT64_C(0x834d0c7085c64652),10084);
    test(UINT64_C(0x3d62d98be0d14011),6748);
    assert(!cv3_find(UINT64_C(0x2301691ee9a5d042),83104));
    assert(!cv3_find(UINT64_C(0xd2751b4976d37540),83232));
    for(int i=0;i<=65536;i++){
        double m=i/1024.,t=.5/(m>.5?m:.5),peak=m*t*(2-t);
        assert(peak<1 && (m>.5?peak<m:peak==m));
    }
    puts("CV2P3 filmic variants, peak, alpha, retired targets and rejection PASS");
}
