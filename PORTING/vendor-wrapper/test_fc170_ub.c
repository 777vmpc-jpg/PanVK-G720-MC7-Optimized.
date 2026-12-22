#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "vka_ub_defer.h"
static uint32_t rng=19472;
static uint32_t rnd(void){rng=rng*1664525u+1013904223u;return rng;}
int main(void){
    vka_ub_q q[2]={{0}}; q[1].m_hash=1;
    uint64_t cached[2][VKA_UBM_N]={{0}}, value[128]={0}, other=0;
    unsigned hits[2]={0},checked=0;
    for(unsigned i=0;i<100000;i++){
        unsigned key=(rnd()>>15)%128,op=(rnd()>>20)%20;
        if(op==0){other++; continue;}
        if(op==1){for(int m=0;m<2;m++)vka_ub_reset(q+m);continue;}
        if(op<6){value[key]=rnd();for(int m=0;m<2;m++){int changed=0;assert(vka_ub_defer(q+m,(uint64_t)key*64,8,&value[key],&changed));}continue;}
        for(int m=0;m<2;m++){
            int slot=vka_ub_memo_find(q+m,(uint64_t)key*64,8,other);
            if(slot>=0){assert(cached[m][slot]==value[key]);hits[m]++;checked++;}
            else {slot=vka_ub_memo_put(q+m,(uint64_t)key*64,8,other);cached[m][slot]=value[key];}
        }
    }
    assert(hits[1]>hits[0]);printf("Uniform memo: %u verified hits, scan %u, hash %u; zero stale values\n",checked,hits[0],hits[1]);
    for(int m=0;m<2;m++)vka_ub_free(q+m);
}
