/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
static bool grid_match(VkPipeline pipe,VkPipelineLayout l,VkDescriptorSet set,
                       struct grid_pipe *p,VkDescriptorBufferInfo *info){
    if(!set||!pipe||!l)return false;
    bool ok=false;
    pthread_mutex_lock(&grid_mu);
    struct grid_set s=grid.sets[GRID_IDX(set)];
    struct grid_view t=grid.views[GRID_IDX(s.view)];
    if(s.set==set&&s.view&&t.view==s.view&&t.gen==s.gen){
        for(unsigned i=0;i<GRID_S;i++){
            struct grid_pipe q=grid.pipes[i];
            if(q.src==pipe&&q.pl.src==l&&q.binding==s.binding){
                *info=t.info;*p=q;ok=true;break;
            }
        }
    }
    pthread_mutex_unlock(&grid_mu);
    return ok;
}
static bool grid_dispatch(PFN_vkCmdDispatch fn,VkCommandBuffer cb,uint32_t x,uint32_t y,uint32_t z){
    if(!atomic_load_explicit(&grid_live,memory_order_relaxed))return false;
    struct bc_cmd *c=bc_find_cmd(cb);
    if(!c||!grid_enabled(c->dev)||!c->p13_compute_known||c->overflow||c->error||
       c->r58_push_tracking||c->simultaneous||!c->ns||c->grid_used>=32)return false;
    struct bc_set_bind *b=&c->sets[c->ns-1];
    /* A different layout may have disturbed the lower sets. */
    for(uint32_t i=c->ns-1;b->first&&i;){
        if(c->sets[i-1].layout!=b->layout)return false;
        b=&c->sets[--i];
    }
    struct grid_pipe p={0};VkDescriptorBufferInfo info={0};
    if(b->first||!b->count||!grid_match(c->compute,b->layout,b->sets[0],&p,&info))return false;
    VkDevice dev=c->dev;
    PFN_vkCmdBindPipeline bind=atomic_load(&bc_native_bind);
    PFN_vkCmdBindDescriptorSets sets=atomic_load(&bc_native_sets);
    PFN_vkAllocateDescriptorSets alloc=GRID_FN(vkAllocateDescriptorSets);
    PFN_vkUpdateDescriptorSets update=GRID_FN(vkUpdateDescriptorSets);
    if(!bind||!sets||!alloc||!update)return false;
    if(!c->grid_pool){
        PFN_vkCreateDescriptorPool create=GRID_FN(vkCreateDescriptorPool);
        VkDescriptorPoolSize size={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,32};
        VkDescriptorPoolCreateInfo pool={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .maxSets=32,.poolSizeCount=1,.pPoolSizes=&size};
        VkDescriptorPool tmp=VK_NULL_HANDLE;
        if(!create||create(dev,&pool,NULL,&tmp)!=VK_SUCCESS)return false;
        c->grid_pool=tmp;
    }
    VkDescriptorSetAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool=c->grid_pool,.descriptorSetCount=1,.pSetLayouts=&grid.extra};
    VkDescriptorSet s=VK_NULL_HANDLE;
    if(alloc(dev,&ai,&s)!=VK_SUCCESS)return false;
    c->grid_used++;
    VkWriteDescriptorSet wr={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=s,
        .descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&info};
    update(dev,1,&wr,0,NULL);
    bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p.alt);
    sets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p.pl.alt,p.pl.extra,1,&s,0,NULL);
    fn(cb,x,y,z);
    bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p.src);
    static atomic_uint reports;
    if(atomic_fetch_add(&reports,1)<12)
        LOGI("MC7 151 grid SSBO dispatch binding=%u words=%u groups=%ux%ux%u",p.binding,MC7_GRID_BYTES/4,x,y,z);
    return true;
}
