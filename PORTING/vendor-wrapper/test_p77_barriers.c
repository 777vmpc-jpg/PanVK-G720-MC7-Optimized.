/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mc7_p77_barriers.h"
int main(void){
    VkMemoryBarrier a[P77_MAX],b[P77_MAX];
    VkMemoryBarrier2 s[P77_MAX],t[P77_MAX];
    uint32_t state=72007;
    for(unsigned r=0;r<4096;r++){
        for(unsigned i=0;i<P77_MAX;i++){
            state=1664525u*state+1013904223u;
            a[i]=(VkMemoryBarrier){.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=(state>>16)&3u,.dstAccessMask=(state>>24)&3u};
            s[i]=(VkMemoryBarrier2){.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,.srcAccessMask=a[i].srcAccessMask,
                .dstAccessMask=a[i].dstAccessMask,.srcStageMask=(state>>20)&3u,.dstStageMask=(state>>29)&1u};
        }
        uint32_t k=p77_legacy(a,P77_MAX,b),l=p77_sync2(s,P77_MAX,t);
        for(unsigned i=0;i<P77_MAX;i++){
            uint32_t n=0,m=0;
            for(unsigned j=0;j<k;j++)if(a[i].srcAccessMask==b[j].srcAccessMask&&a[i].dstAccessMask==b[j].dstAccessMask)n++;
            for(unsigned j=0;j<l;j++)if(s[i].srcAccessMask==t[j].srcAccessMask&&s[i].dstAccessMask==t[j].dstAccessMask&&s[i].srcStageMask==t[j].srcStageMask&&s[i].dstStageMask==t[j].dstStageMask)m++;
            assert(n==1&&m==1);
        }
        assert(k<=P77_MAX&&l<=P77_MAX);
    }
    a[1].pNext=&s[0];s[1].pNext=&a[0];
    assert(p77_legacy(a,P77_MAX,b)==P77_MAX&&p77_sync2(s,P77_MAX,t)==P77_MAX);
    assert(p77_legacy(a,P77_MAX+1,b)==P77_MAX+1&&p77_sync2(s,P77_MAX+1,t)==P77_MAX+1);
    puts("PASS P77: 4096 exact global dependency dedup cases, extension and size guards");
}
