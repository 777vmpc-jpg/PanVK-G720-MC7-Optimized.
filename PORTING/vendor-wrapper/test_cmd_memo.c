#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <vulkan/vulkan.h>
struct bc_cmd {int value;};
#include "mc7_cmd_memo.h"
int main(void){
    struct mc7_cmd_memo memo[MC7_CMD_BUCKETS]={0};
    struct bc_cmd x={1},y={2};
    VkCommandBuffer a=(VkCommandBuffer)(uintptr_t)1,b=(VkCommandBuffer)(uintptr_t)2;
    unsigned misses=0;
    for(unsigned i=0;i<20000;i++){
        unsigned slot=i&1?17:81;
        VkCommandBuffer cb=i&1?a:b;
        struct bc_cmd *p=i&1?&x:&y;
        if(!mc7_cmd_memo_get(&memo[slot],cb,1)){misses++;mc7_cmd_memo_put(&memo[slot],cb,p,1);}
        assert(mc7_cmd_memo_get(&memo[slot],cb,1)==p);
    }
    assert(misses==2);
    assert(!mc7_cmd_memo_get(&memo[17],a,2));
    assert(!mc7_cmd_memo_get(&memo[17],b,1));
    mc7_cmd_memo_put(&memo[17],a,NULL,2);
    assert(!mc7_cmd_memo_get(&memo[17],a,2));
    mc7_cmd_memo_put(&memo[17],a,&y,2);
    assert(mc7_cmd_memo_get(&memo[17],a,2)==&y);
    puts("R124 command memo: bucket collision, positive-only and lifetime tests passed");
}
