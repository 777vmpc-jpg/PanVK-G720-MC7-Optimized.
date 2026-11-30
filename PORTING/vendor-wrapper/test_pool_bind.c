/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef uint64_t VkPipelineLayout;
typedef uint64_t VkDescriptorSet;
#define VK_NULL_HANDLE 0
#include "mc7_pool_bind.h"
int main(void){
    struct mc7_pool_bind_state s={0};
    VkDescriptorSet zero=100,p[2]={200,201},q[2]={200,202};
    assert(!mc7_pool_bind_repeat(&s,1,1,2,p,0));
    assert(!mc7_pool_bind_repeat(&s,1,0,1,&zero,0));
    assert(!mc7_pool_bind_repeat(&s,1,1,2,p,0));
    assert(mc7_pool_bind_repeat(&s,1,0,1,&zero,0));
    assert(mc7_pool_bind_repeat(&s,1,1,2,p,0));
    zero++;
    assert(!mc7_pool_bind_repeat(&s,1,0,1,&zero,0));
    assert(mc7_pool_bind_repeat(&s,1,1,2,p,0));
    assert(!mc7_pool_bind_repeat(&s,1,1,2,q,0));
    assert(!mc7_pool_bind_repeat(&s,1,1,1,p,0));
    assert(!mc7_pool_bind_repeat(&s,1,1,2,p,0));
    assert(mc7_pool_bind_repeat(&s,1,1,2,p,0));
    assert(!mc7_pool_bind_repeat(&s,2,0,1,&zero,0));
    assert(!mc7_pool_bind_repeat(&s,2,1,2,p,0));
    assert(mc7_pool_bind_repeat(&s,2,1,2,p,0));
    assert(!mc7_pool_bind_repeat(&s,2,1,2,p,1));
    assert(!mc7_pool_bind_repeat(&s,2,1,2,p,0));
    assert(!mc7_pool_bind_repeat(&s,2,0,1,&zero,0));
    assert(!mc7_pool_bind_repeat(&s,2,1,2,p,0));
    mc7_pool_bind_clear(&s);
    assert(!mc7_pool_bind_repeat(&s,2,1,2,p,0));
    assert(!mc7_pool_bind_repeat(&s,2,0,1,&zero,0));
    assert(mc7_pool_bind_repeat(&s,2,0,1,&zero,0));
    assert(!mc7_pool_bind_repeat(&s,2,0,1,&zero,1));
    assert(!mc7_pool_bind_repeat(&s,2,0,1,&zero,0));
    assert(mc7_pool_bind_repeat(&s,2,0,1,&zero,0));
    assert(!mc7_pool_bind_repeat(&s,3,0,1,&zero,0));
    assert(!mc7_pool_bind_repeat(&s,3,1,2,p,0));
    assert(mc7_pool_bind_repeat(&s,3,0,1,&zero,0));
    puts("R53 descriptor pool and set-zero state cases passed");
}
