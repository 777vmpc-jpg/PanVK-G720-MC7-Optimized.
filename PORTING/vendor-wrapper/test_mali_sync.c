/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_mali_sync.h"
static VkMappedMemoryRange range(uint64_t m,uint64_t off,uint64_t size){
    return (VkMappedMemoryRange){.sType=VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
        .memory=(VkDeviceMemory)(uintptr_t)m,.offset=off,.size=size};
}
int main(void){
    VkMappedMemoryRange a[6]={range(1,256,256),range(1,0,256),range(1,128,256),
        range(1,768,128),range(2,0,256),range(2,256,VK_WHOLE_SIZE)},b[6];
    assert(mc7_sync_merge(6,a,b)==4);
    assert(b[0].offset==0&&b[0].size==512);
    assert(b[1].offset==768&&b[1].size==128);
    assert(b[2].memory==a[4].memory&&b[3].size==VK_WHOLE_SIZE);
    a[1].pNext=&a[0];assert(mc7_sync_merge(2,a,b)==2);
    a[0]=range(1,UINT64_MAX-7,16);a[1]=range(1,0,16);
    assert(mc7_sync_merge(2,a,b)==2);
    for(uint64_t n=1;n<=8ull*1024*1024;n+=4093){
        uint64_t x=mc7_compact_scratch(n,8ull*1024*1024,true);
        uint64_t y=mc7_compact_scratch(n,8ull*1024*1024,false);
        assert(x>=n&&x<=y&&x%4096==0);
    }
    assert(mc7_compact_scratch(65537,8ull*1024*1024,true)==98304);
    assert(mc7_compact_scratch(65537,8ull*1024*1024,false)==131072);
    assert(mc7_compact_scratch(8ull*1024*1024+1,8ull*1024*1024,true)==0);
    puts("P95 mapped range union and scratch size tests passed");
    return 0;
}
