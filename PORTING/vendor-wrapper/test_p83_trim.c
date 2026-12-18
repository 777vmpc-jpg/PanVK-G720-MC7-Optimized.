/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_shader_cache.h"
/* Force a single cache set to exercise collisions without external Mesa. */
uint64_t mc7_mesa_hash(const uint32_t *src,size_t n){(void)src;(void)n;return 0;}
int main(void){
    assert(p83_pressure_level(0,2)==2);
    assert(p83_pressure_level(511,0)==2&&p83_pressure_level(512,0)==1);
    assert(p83_pressure_level(768,2)==2&&p83_pressure_level(896,2)==1);
    assert(p83_pressure_level(1023,1)==1&&p83_pressure_level(1024,1)==0);
    assert(p83_pressure_level(768,0)==0);
    assert(p85_pressure_level(1400,0,3.0,0.0)==1);
    assert(p85_pressure_level(1400,0,8.0,0.0)==2);
    assert(p85_pressure_level(1400,0,-1.0,205.0)==2);
    assert(p85_pressure_level(1400,0,-1.0,55.0)==1);
    assert(p85_pressure_level(2048,0,99.0,999.0)==0);
    assert(p85_pressure_level(0,2,-1.0,-1.0)==2);
    uint32_t key[5][256]={{0}},value[5]={0x07230203,1,2,3,4};
    size_t n;uint32_t *out;
    for(unsigned i=0;i<5;i++)key[i][0]=i+1;
    for(unsigned i=0;i<4;i++)r103_ram_put(key[i],256,value,5);
    assert(r103_ram_get(key[0],256,&out,&n)==1);free(out);
    assert(p83_trim_ram(1)==2);
    assert(!r103_ram_get(key[1],256,&out,&n)&&!r103_ram_get(key[2],256,&out,&n));
    assert(r103_ram_get(key[3],256,&out,&n)==1);free(out);
    assert(p83_trim_ram(2)==1);
    assert(!r103_ram_get(key[0],256,&out,&n));
    r103_ram_put(key[4],256,value,5);
    assert(!r103_ram_get(key[3],256,&out,&n));
    assert(r103_ram_get(key[4],256,&out,&n)==1);free(out);
    assert(p83_trim_ram(0)==0);
    r103_ram_put(key[0],256,value,5);
    assert(r103_ram_get(key[0],256,&out,&n)==1);free(out);
    assert(r103_ram_get(key[4],256,&out,&n)==1);free(out);
    for(unsigned i=0;i<R103_RAM_SLOTS;i++)free(r103_ram[i].payload);
    /* Exercise the existing unrelated static disk functions to keep the
     * strict standalone fixture warning-free. Invalid fd never mutates. */
    assert(!r64_cache_get(-1,key[0],256,&out,&n));
    assert(!r64_cache_put(-1,key[0],256,value,5));
    assert(!p12_index_init(-1));
    puts("P83 memory pressure hysteresis, bounded LRU trim and refill PASS");
    return 0;
}
