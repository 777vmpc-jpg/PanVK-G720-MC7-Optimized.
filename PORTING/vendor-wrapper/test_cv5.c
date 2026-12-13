// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include "mc7_cv5.h"
int main(void){
#define OP(n,x) (((n)<<16)|(x))
    uint32_t w[]={0x07230203,0x10300,0,5300,0,
        OP(4,43),4,2050,0x3f000000, OP(5,136),4,1948,1946,1945,
        OP(7,95),5,1983,1982,1981,2,1933, OP(4,112),4,1999,1964,
        OP(5,133),4,2007,1999,2006, OP(5,133),4,2011,1999,2010,
        OP(5,133),4,2016,1999,2015, OP(5,133),4,2020,1999,2019};
    size_t bytes=0;
    uint32_t *p=cv5_shadow_x(w,sizeof w,&bytes);
    assert(p&&p[3]==5310&&bytes==sizeof w+196);
    assert(!memcmp(p+5,w+5,20*4));
    for(size_t i=bytes/4-20;i<bytes/4;i+=5)assert(p[i+3]==5309);
    assert(!cv5_shadow_x(p,bytes,&bytes));
    free(p);
    assert(!cv5_shadow_x(w,sizeof w-4,&bytes));
    w[17]=0;
    assert(!cv5_shadow_x(w,sizeof w,&bytes));
}
