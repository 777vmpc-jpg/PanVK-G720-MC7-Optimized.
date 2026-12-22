#include <stdio.h>
#include <stdint.h>
#include <stdatomic.h>
#include <assert.h>
typedef uint64_t VkBuffer;
typedef uint64_t VkDeviceSize;
static _Atomic(void *) g_rlc_tp;
static _Atomic uint64_t g_sg_gen=1;
static uint64_t sparse_gen=1, calls;
static uint64_t nvn_sparse_gen(void){return sparse_gen;}
static int memo=1;
#define VKA_ENV(k,d) memo
#include "fc170-gar.inc"

static uint64_t gpu_addr_run(uint64_t addr,uint64_t len,VkBuffer *buf,VkDeviceSize *off){
    calls++; if(!len||addr==0||addr%4096==123)return 0;
    *buf=addr/65536+g_sg_gen*100000+sparse_gen*10000000;
    *off=addr%65536;
    uint64_t run=65536-*off;return run<len?run:len;
}
static uint32_t rng=343243;
static uint32_t rnd(void){rng=rng*1664525u+1013904223u;return rng;}
int main(void){
    atomic_store(&g_rlc_tp,__builtin_thread_pointer());
    unsigned hits=0;for(unsigned i=0;i<100000;i++){
        unsigned op=rnd()%100;
        if(op==0)atomic_fetch_add(&g_sg_gen,1);
        if(op==1)sparse_gen++;
        uint64_t a=(uint64_t)((rnd()>>12)%64)*4096+((rnd()>>16)%4)*256;
        uint64_t l=1u<<((rnd()>>26)%17);
        VkBuffer b0=0,b1=0;VkDeviceSize o0=0,o1=0;memo=0;
        uint64_t n0=vka_gpu_addr_run(a,l,&b0,&o0);memo=1;uint64_t before=calls;
        uint64_t n1=vka_gpu_addr_run(a,l,&b1,&o1);
        assert(n0==n1&&b0==b1&&o0==o1);hits+=(calls==before);
    }
    assert(hits>0);printf("Address memo: 100000 exact comparisons; %u hits; zero stale results\n",hits);
}
