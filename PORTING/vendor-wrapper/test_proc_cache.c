/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <vulkan/vulkan.h>
#include "mc7_proc_cache.h"
static void a(void){}
static void b(void){}
static void c(void){}
int main(void){
    struct mc7_proc_bucket bucket={0};
    VkDevice d=(VkDevice)(uintptr_t)1,other=(VkDevice)(uintptr_t)2;
    const char *x="vkAllocateMemory",*y="vkCreateBuffer",*z="vkFreeMemory";
    assert(!mc7_proc_get(&bucket,d,x,1));
    mc7_proc_put(&bucket,d,x,a,1);
    mc7_proc_put(&bucket,d,y,b,1);
    assert(mc7_proc_get(&bucket,d,x,1)==a);
    assert(mc7_proc_get(&bucket,d,y,1)==b);
    assert(!mc7_proc_get(&bucket,other,y,1));
    assert(!mc7_proc_get(&bucket,d,y,2));
    mc7_proc_put(&bucket,d,z,NULL,1);
    assert(mc7_proc_get(&bucket,d,x,1)==a);
    mc7_proc_put(&bucket,d,z,c,1);
    assert(mc7_proc_get(&bucket,d,z,1)==c);
    assert(mc7_proc_get(&bucket,d,x,1)==a);
    assert(!mc7_proc_get(&bucket,d,y,1));
    mc7_proc_put(&bucket,other,x,b,2);
    assert(mc7_proc_get(&bucket,other,x,2)==b);
    assert(!mc7_proc_get(&bucket,d,x,2));
    /* Two colliding hot literals: 2 native resolutions, not 20000. */
    bucket=(struct mc7_proc_bucket){0};unsigned misses=0;
    for(unsigned i=0;i<20000;i++){
        const char *s=i&1?x:y;
        if(!mc7_proc_get(&bucket,d,s,3)){misses++;mc7_proc_put(&bucket,d,s,a,3);}
    }
    assert(misses==2);
    puts("R121 internal dispatch: collision, lifetime, NULL and device isolation passed");
}
