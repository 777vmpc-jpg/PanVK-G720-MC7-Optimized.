/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* Conservative state for the inspected NX host: exact layout identity,
 * set 0 followed by texture-pool sets 1/2, no dynamic offsets. */
struct mc7_pool_bind_state {
    VkPipelineLayout layout;
    VkDescriptorSet pool[2];
    VkDescriptorSet set0;
    uint32_t count;
    bool zero;
};
static inline void mc7_pool_bind_clear(struct mc7_pool_bind_state *s){
    *s=(struct mc7_pool_bind_state){0};
}
static inline bool mc7_pool_bind_repeat(struct mc7_pool_bind_state *s,VkPipelineLayout layout,
    uint32_t first,uint32_t n,const VkDescriptorSet *sets,uint32_t ndyn){
    if(!layout||!sets||ndyn||!n){
        mc7_pool_bind_clear(s);return false;
    }
    if(first==0&&n==1){
        if(s->layout!=layout)mc7_pool_bind_clear(s);
        bool same=s->zero&&s->layout==layout&&sets[0]!=VK_NULL_HANDLE&&s->set0==sets[0];
        s->layout=layout;s->zero=sets[0]!=VK_NULL_HANDLE;s->set0=sets[0];
        if(!s->zero)s->count=0;
        return same;
    }
    if(first!=1||n>2||!s->zero||s->layout!=layout||
       !sets[0]||(n==2&&!sets[1])){
        mc7_pool_bind_clear(s);return false;
    }
    bool same=s->count==n&&s->pool[0]==sets[0]&&(n==1||s->pool[1]==sets[1]);
    s->count=n;s->pool[0]=sets[0];s->pool[1]=n==2?sets[1]:VK_NULL_HANDLE;
    return same;
}
