/* P40: automatic compute-only texel retype, ordinary generic Vulkan apps.
 * Never rewrite a graphics shader or mutate a descriptor. Unknown state
 * falls back to original pipeline. All native calls outside the mutex. */
#include "mc7_p40_candidate.h"
#define P40_N 256
#define H40(x) ((uint64_t)(uintptr_t)(x))
#define K40(T,x) ((T)(uintptr_t)(x))
struct p40_rec {VkDevice dev;uint64_t h,a,b,c,d;};
static struct p40_rec p40_devs[P40_N],p40_dl[P40_N],p40_pl[P40_N],p40_sm[P40_N],p40_pi[P40_N],p40_v[P40_N],p40_ds[P40_N],p40_cb[P40_N];
static pthread_mutex_t p40_mu=PTHREAD_MUTEX_INITIALIZER;
static uint64_t p40_generation;
static struct p40_rec *p40_get(struct p40_rec *t,VkDevice dev,uint64_t h){
    if(!h)return NULL;
    for(unsigned i=0;i<P40_N;i++)if(t[i].h==h&&(!dev||t[i].dev==dev))return t+i;
    return NULL;
}
static struct p40_rec *p40_put(struct p40_rec *t,VkDevice dev,uint64_t h){
    if(!h)return NULL;
    struct p40_rec *p=p40_get(t,dev,h);
    if(!p)for(unsigned i=0;i<P40_N;i++)if(!t[i].h){p=t+i;break;}
    if(p)*p=(struct p40_rec){.dev=dev,.h=h};
    return p;
}
static void p40_del(struct p40_rec *t,VkDevice dev,uint64_t h){
    struct p40_rec *p=p40_get(t,dev,h);if(p)memset(p,0,sizeof(*p));
}
static struct p40_rec p40_copy(struct p40_rec *t,VkDevice dev,uint64_t h){
    struct p40_rec r={0};pthread_mutex_lock(&p40_mu);
    struct p40_rec *p=p40_get(t,dev,h);if(p)r=*p;
    pthread_mutex_unlock(&p40_mu);return r;
}
static bool p40_auto(void){
    const char *e=getenv("MC7_TEXEL_AUTO");
    /* P84: an unknown Vulkan application may use any descriptor lifetime model.
     * Preserve native behavior by default; retain the experiment as explicit opt-in. */
    return !nx_compat_mode()&&!p30_mali_process&&!p37_enabled()&&e&&!strcmp(e,"1");
}
static bool p40_dev_ok(VkDevice dev){return p40_copy(p40_devs,dev,H40(dev)).h!=0;}
#define P40_FN(name) PFN_##name fn=(PFN_##name)vendor_device_proc(dev,#name)
static VKAPI_ATTR VkResult VKAPI_CALL p40_create_dev(VkPhysicalDevice pd,const VkDeviceCreateInfo *ci,const VkAllocationCallbacks *a,VkDevice *out){
    PFN_vkCreateDevice fn=atomic_load(&native_create_device);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(pd,ci,a,out);if(r!=VK_SUCCESS||!p40_auto()||a)return r;
    const char *const unsafe[]={"VK_EXT_descriptor_buffer","VK_EXT_shader_object","VK_KHR_maintenance6","VK_KHR_push_descriptor","VK_EXT_device_generated_commands","VK_NV_device_generated_commands","VK_NV_device_generated_commands_compute"};
    for(uint32_t i=0;i<ci->enabledExtensionCount;i++)for(unsigned j=0;j<sizeof(unsafe)/sizeof(unsafe[0]);j++)
        if(!strcmp(ci->ppEnabledExtensionNames[i],unsafe[j]))return r;
    pthread_mutex_lock(&p40_mu);p40_put(p40_devs,*out,H40(*out));pthread_mutex_unlock(&p40_mu);return r;
}
static VKAPI_ATTR void VKAPI_CALL p40_destroy_dev(VkDevice dev,const VkAllocationCallbacks *a){
    P40_FN(vkDestroyDevice);pthread_mutex_lock(&p40_mu);
    struct p40_rec *tables[]={p40_devs,p40_dl,p40_pl,p40_sm,p40_pi,p40_v,p40_ds,p40_cb};
    for(unsigned t=0;t<sizeof(tables)/sizeof(tables[0]);t++)for(unsigned i=0;i<P40_N;i++)
        if(tables[t][i].dev==dev)memset(&tables[t][i],0,sizeof(tables[t][i]));
    pthread_mutex_unlock(&p40_mu);if(fn)fn(dev,a);
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_create_dl(VkDevice dev,const VkDescriptorSetLayoutCreateInfo *ci,const VkAllocationCallbacks *a,VkDescriptorSetLayout *out){
    P40_FN(vkCreateDescriptorSetLayout);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,a,out);if(r!=VK_SUCCESS||a||ci->flags||ci->pNext||!p40_dev_ok(dev))return r;
    int b=-1;for(uint32_t i=0;i<ci->bindingCount;i++){
        const VkDescriptorSetLayoutBinding *p=ci->pBindings+i;
        if(p->descriptorCount!=1)return r;
        if(p->descriptorType==VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER){
            if(b>=0||p->binding>=64||!(p->stageFlags&VK_SHADER_STAGE_COMPUTE_BIT))return r;
            b=(int)p->binding;
        }
    }if(b<0)return r;
    pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_put(p40_dl,dev,H40(*out));
    if(p){p->a=++p40_generation;p->b=(uint64_t)b;}pthread_mutex_unlock(&p40_mu);return r;
}
#define P40_DESTROY(name,func,Type,table) static VKAPI_ATTR void VKAPI_CALL func(VkDevice dev,Type h,const VkAllocationCallbacks *a){P40_FN(name);pthread_mutex_lock(&p40_mu);p40_del(table,dev,H40(h));pthread_mutex_unlock(&p40_mu);if(fn)fn(dev,h,a);}
P40_DESTROY(vkDestroyDescriptorSetLayout,p40_destroy_dl,VkDescriptorSetLayout,p40_dl)
P40_DESTROY(vkDestroyPipelineLayout,p40_destroy_pl,VkPipelineLayout,p40_pl)
P40_DESTROY(vkDestroyBufferView,p40_destroy_view,VkBufferView,p40_v)
static VKAPI_ATTR VkResult VKAPI_CALL p40_create_pl(VkDevice dev,const VkPipelineLayoutCreateInfo *ci,const VkAllocationCallbacks *a,VkPipelineLayout *out){
    P40_FN(vkCreatePipelineLayout);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,a,out);if(r!=VK_SUCCESS||a||ci->pNext||ci->flags||ci->setLayoutCount!=1)return r;
    struct p40_rec d=p40_copy(p40_dl,dev,H40(ci->pSetLayouts[0]));if(!d.h)return r;
    pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_put(p40_pl,dev,H40(*out));if(p){p->a=d.a;p->b=d.b;}pthread_mutex_unlock(&p40_mu);return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_create_view(VkDevice dev,const VkBufferViewCreateInfo *ci,const VkAllocationCallbacks *a,VkBufferView *out){
    P40_FN(vkCreateBufferView);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,a,out);unsigned f=p40_format(ci->format);
    if(r==VK_SUCCESS&&f&&p40_dev_ok(dev)){pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_put(p40_v,dev,H40(*out));if(p)p->a=f;pthread_mutex_unlock(&p40_mu);}return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_alloc_ds(VkDevice dev,const VkDescriptorSetAllocateInfo *ci,VkDescriptorSet *out){
    P40_FN(vkAllocateDescriptorSets);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,ci,out);if(r!=VK_SUCCESS||ci->pNext)return r;pthread_mutex_lock(&p40_mu);
    for(uint32_t i=0;i<ci->descriptorSetCount;i++){struct p40_rec *d=p40_get(p40_dl,dev,H40(ci->pSetLayouts[i]));
        if(d){struct p40_rec *p=p40_put(p40_ds,dev,H40(out[i]));if(p){p->a=d->a;p->b=d->b;p->c=H40(ci->descriptorPool);}}}
    pthread_mutex_unlock(&p40_mu);return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_free_ds(VkDevice dev,VkDescriptorPool pool,uint32_t n,const VkDescriptorSet *sets){
    P40_FN(vkFreeDescriptorSets);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=fn(dev,pool,n,sets);if(r==VK_SUCCESS){pthread_mutex_lock(&p40_mu);for(uint32_t i=0;i<n;i++)p40_del(p40_ds,dev,H40(sets[i]));pthread_mutex_unlock(&p40_mu);}return r;
}
static void p40_clear_pool(struct p40_rec *t,VkDevice dev,uint64_t pool,bool cmd,bool remove){
    pthread_mutex_lock(&p40_mu);
    for (unsigned i = 0; i < P40_N; i++) {
        if (t[i].dev == dev && (cmd ? t[i].a : t[i].c) == pool) {
            if (remove || !cmd) {
                memset(t + i, 0, sizeof(*t));
            } else {
                t[i].b = t[i].c = t[i].d = 0;
            }
        }
    }
    pthread_mutex_unlock(&p40_mu);
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_reset_dp(VkDevice dev,VkDescriptorPool pool,VkDescriptorPoolResetFlags flags){
    P40_FN(vkResetDescriptorPool);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;VkResult r=fn(dev,pool,flags);if(r==VK_SUCCESS)p40_clear_pool(p40_ds,dev,H40(pool),false,true);return r;
}
static VKAPI_ATTR void VKAPI_CALL p40_destroy_dp(VkDevice dev,VkDescriptorPool pool,const VkAllocationCallbacks *a){
    P40_FN(vkDestroyDescriptorPool);p40_clear_pool(p40_ds,dev,H40(pool),false,true);if(fn)fn(dev,pool,a);
}
static VKAPI_ATTR void VKAPI_CALL p40_update_ds(VkDevice dev,uint32_t n,const VkWriteDescriptorSet *w,uint32_t m,const VkCopyDescriptorSet *c){
    P40_FN(vkUpdateDescriptorSets);if(!fn)return;fn(dev,n,w,m,c);pthread_mutex_lock(&p40_mu);
    for(uint32_t i=0;i<n;i++){struct p40_rec *p=p40_get(p40_ds,dev,H40(w[i].dstSet));if(!p)continue;
        if(w[i].descriptorType==VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER){p->d=0;
            if(w[i].dstBinding==p->b&&!w[i].dstArrayElement&&w[i].descriptorCount==1&&!w[i].pNext&&w[i].pTexelBufferView){
                struct p40_rec *v=p40_get(p40_v,dev,H40(*w[i].pTexelBufferView));if(v)p->d=v->a;
            }}}
    for(uint32_t i=0;i<m;i++){struct p40_rec *p=p40_get(p40_ds,dev,H40(c[i].dstSet));if(p)p->d=0;}pthread_mutex_unlock(&p40_mu);
}
static void p40_template(VkDevice dev,VkDescriptorSet set,VkDescriptorUpdateTemplate t,const void *data,const char *name){
    PFN_vkUpdateDescriptorSetWithTemplate fn=(PFN_vkUpdateDescriptorSetWithTemplate)vendor_device_proc(dev,name);if(fn)fn(dev,set,t,data);
    pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_get(p40_ds,dev,H40(set));if(p)p->d=0;pthread_mutex_unlock(&p40_mu);
}
static VKAPI_ATTR void VKAPI_CALL p40_template_core(VkDevice d,VkDescriptorSet s,VkDescriptorUpdateTemplate t,const void *p){p40_template(d,s,t,p,"vkUpdateDescriptorSetWithTemplate");}
static VKAPI_ATTR void VKAPI_CALL p40_template_khr(VkDevice d,VkDescriptorSet s,VkDescriptorUpdateTemplate t,const void *p){p40_template(d,s,t,p,"vkUpdateDescriptorSetWithTemplateKHR");}
static VKAPI_ATTR VkResult VKAPI_CALL p40_create_sm(VkDevice dev,const VkShaderModuleCreateInfo *ci,const VkAllocationCallbacks *a,VkShaderModule *out){
    P40_FN(vkCreateShaderModule);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;VkResult r=fn(dev,ci,a,out);
    if(r!=VK_SUCCESS||a||ci->pNext||ci->flags||ci->codeSize%4||!p40_dev_ok(dev))return r;
    int b=p40_binding(ci->pCode,ci->codeSize/4);if(b<0)return r;
    PFN_vkDestroyShaderModule destroy=(PFN_vkDestroyShaderModule)vendor_device_proc(dev,"vkDestroyShaderModule");if(!destroy)return r;
    VkShaderModule v[2]={0};for(unsigned i=0;i<2;i++){uint32_t *words=NULL;size_t n=0;uint64_t mask=UINT64_C(1)<<b;
        if(mc7_p37_retype(ci->pCode,ci->codeSize/4,i?0:mask,i?mask:0,&words,&n)){
            VkShaderModuleCreateInfo copy=*ci;copy.pCode=words;copy.codeSize=n*4;
            if(fn(dev,&copy,NULL,&v[i])!=VK_SUCCESS){if(v[i])destroy(dev,v[i],NULL);v[i]=VK_NULL_HANDLE;}free(words);}}
    bool kept=false;if(v[0]||v[1]){pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_put(p40_sm,dev,H40(*out));
        if(p){p->a=(uint64_t)b;p->b=H40(v[0]);p->c=H40(v[1]);kept=true;}pthread_mutex_unlock(&p40_mu);}
    if(!kept)for(unsigned i=0;i<2;i++)if(v[i])destroy(dev,v[i],NULL);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p40_destroy_sm(VkDevice dev,VkShaderModule h,const VkAllocationCallbacks *a){
    P40_FN(vkDestroyShaderModule);struct p40_rec r=p40_copy(p40_sm,dev,H40(h));pthread_mutex_lock(&p40_mu);p40_del(p40_sm,dev,H40(h));pthread_mutex_unlock(&p40_mu);
    if(fn){if(r.b)fn(dev,K40(VkShaderModule,r.b),NULL);if(r.c)fn(dev,K40(VkShaderModule,r.c),NULL);fn(dev,h,a);}
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_create_pi(VkDevice dev,VkPipelineCache cache,uint32_t n,const VkComputePipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    P40_FN(vkCreateComputePipelines);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;VkResult r=fn(dev,cache,n,ci,a,out);
    if(r!=VK_SUCCESS||n!=1||a||ci->pNext||ci->flags||ci->stage.pNext||ci->stage.flags||ci->stage.stage!=VK_SHADER_STAGE_COMPUTE_BIT)return r;
    struct p40_rec s=p40_copy(p40_sm,dev,H40(ci->stage.module)),l=p40_copy(p40_pl,dev,H40(ci->layout));if(!s.h||!l.h||s.a!=l.b)return r;
    PFN_vkDestroyPipeline destroy=(PFN_vkDestroyPipeline)vendor_device_proc(dev,"vkDestroyPipeline");if(!destroy)return r;
    VkPipeline v[2]={0};uint64_t mod[2]={s.b,s.c};
    for(unsigned i=0;i<2;i++)if(mod[i]){VkComputePipelineCreateInfo copy=*ci;copy.stage.module=K40(VkShaderModule,mod[i]);
        if(fn(dev,cache,1,&copy,NULL,&v[i])!=VK_SUCCESS){if(v[i])destroy(dev,v[i],NULL);v[i]=VK_NULL_HANDLE;}}
    bool kept=false;if(v[0]||v[1]){pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_put(p40_pi,dev,H40(*out));
        if(p){p->a=l.a;p->b=l.b;p->c=H40(v[0]);p->d=H40(v[1]);kept=true;}pthread_mutex_unlock(&p40_mu);}
    if(!kept)for(unsigned i=0;i<2;i++)if(v[i])destroy(dev,v[i],NULL);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL p40_destroy_pi(VkDevice dev,VkPipeline h,const VkAllocationCallbacks *a){
    P40_FN(vkDestroyPipeline);struct p40_rec r=p40_copy(p40_pi,dev,H40(h));pthread_mutex_lock(&p40_mu);p40_del(p40_pi,dev,H40(h));pthread_mutex_unlock(&p40_mu);
    if(fn){if(r.c)fn(dev,K40(VkPipeline,r.c),NULL);if(r.d)fn(dev,K40(VkPipeline,r.d),NULL);fn(dev,h,a);}
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_alloc_cb(VkDevice dev,const VkCommandBufferAllocateInfo *ci,VkCommandBuffer *out){
    P40_FN(vkAllocateCommandBuffers);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;VkResult r=fn(dev,ci,out);
    if(r==VK_SUCCESS&&p40_dev_ok(dev)){pthread_mutex_lock(&p40_mu);for(uint32_t i=0;i<ci->commandBufferCount;i++){struct p40_rec *p=p40_put(p40_cb,dev,H40(out[i]));if(p)p->a=H40(ci->commandPool);}pthread_mutex_unlock(&p40_mu);}return r;
}
static VKAPI_ATTR void VKAPI_CALL p40_free_cb(VkDevice dev,VkCommandPool pool,uint32_t n,const VkCommandBuffer *cb){
    P40_FN(vkFreeCommandBuffers);pthread_mutex_lock(&p40_mu);for(uint32_t i=0;i<n;i++)p40_del(p40_cb,dev,H40(cb[i]));pthread_mutex_unlock(&p40_mu);if(fn)fn(dev,pool,n,cb);
}
static VKAPI_ATTR VkResult VKAPI_CALL p40_reset_cp(VkDevice dev,VkCommandPool pool,VkCommandPoolResetFlags flags){
    P40_FN(vkResetCommandPool);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;VkResult r=fn(dev,pool,flags);if(r==VK_SUCCESS)p40_clear_pool(p40_cb,dev,H40(pool),true,false);return r;
}
static VKAPI_ATTR void VKAPI_CALL p40_destroy_cp(VkDevice dev,VkCommandPool pool,const VkAllocationCallbacks *a){
    P40_FN(vkDestroyCommandPool);p40_clear_pool(p40_cb,dev,H40(pool),true,true);if(fn)fn(dev,pool,a);
}
#define P40_CMD(name) static _Atomic(PFN_##name) p40_raw_##name
P40_CMD(vkBeginCommandBuffer);P40_CMD(vkCmdBindPipeline);P40_CMD(vkCmdBindDescriptorSets);P40_CMD(vkCmdDispatch);P40_CMD(vkCmdExecuteCommands);
#define P40_CFN(name) struct p40_rec cmd=p40_copy(p40_cb,NULL,H40(cb)); PFN_##name fn=cmd.dev?(PFN_##name)vendor_device_proc(cmd.dev,#name):atomic_load(&p40_raw_##name)
static void p40_clear_cb(VkCommandBuffer cb){pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_get(p40_cb,NULL,H40(cb));if(p)p->b=p->c=p->d=0;pthread_mutex_unlock(&p40_mu);}
static VKAPI_ATTR VkResult VKAPI_CALL p40_begin(VkCommandBuffer cb,const VkCommandBufferBeginInfo *ci){
    P40_CFN(vkBeginCommandBuffer);if(!fn)return VK_ERROR_INITIALIZATION_FAILED;VkResult r=fn(cb,ci);if(r==VK_SUCCESS)p40_clear_cb(cb);return r;
}
static VKAPI_ATTR void VKAPI_CALL p40_bind_pi(VkCommandBuffer cb,VkPipelineBindPoint point,VkPipeline pi){
    P40_CFN(vkCmdBindPipeline);if(!fn)return;fn(cb,point,pi);
    if(point==VK_PIPELINE_BIND_POINT_COMPUTE){pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_get(p40_cb,NULL,H40(cb));if(p)p->b=H40(pi);pthread_mutex_unlock(&p40_mu);}
}
static VKAPI_ATTR void VKAPI_CALL p40_bind_ds(VkCommandBuffer cb,VkPipelineBindPoint point,VkPipelineLayout layout,uint32_t first,uint32_t n,const VkDescriptorSet *sets,uint32_t count,const uint32_t *offsets){
    P40_CFN(vkCmdBindDescriptorSets);if(!fn)return;fn(cb,point,layout,first,n,sets,count,offsets);
    if(point==VK_PIPELINE_BIND_POINT_COMPUTE){pthread_mutex_lock(&p40_mu);struct p40_rec *p=p40_get(p40_cb,NULL,H40(cb));
        if(p){p->c=p->d=0;struct p40_rec *l=p40_get(p40_pl,p->dev,H40(layout));if(l&&!first&&n==1){p->c=H40(sets[0]);p->d=l->a;}}pthread_mutex_unlock(&p40_mu);}
}
static VKAPI_ATTR void VKAPI_CALL p40_execute(VkCommandBuffer cb,uint32_t n,const VkCommandBuffer *secondary){
    P40_CFN(vkCmdExecuteCommands);if(fn)fn(cb,n,secondary);p40_clear_cb(cb);
}
static VKAPI_ATTR void VKAPI_CALL p40_dispatch(VkCommandBuffer cb,uint32_t x,uint32_t y,uint32_t z){
    P40_CFN(vkCmdDispatch);if(!fn)return;uint64_t selected=0,original=0;
    if(cmd.dev&&cmd.b&&cmd.c&&cmd.d){pthread_mutex_lock(&p40_mu);
        struct p40_rec *p=p40_get(p40_pi,cmd.dev,cmd.b),*s=p40_get(p40_ds,cmd.dev,cmd.c);
        if(p&&s&&p->a==s->a&&p->a==cmd.d&&p->b==s->b){original=cmd.b;selected=s->d==1?p->c:s->d==2?p->d:0;}pthread_mutex_unlock(&p40_mu);}
    PFN_vkCmdBindPipeline bind=selected?(PFN_vkCmdBindPipeline)vendor_device_proc(cmd.dev,"vkCmdBindPipeline"):NULL;
    if(bind){bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,K40(VkPipeline,selected));fn(cb,x,y,z);bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,K40(VkPipeline,original));
        static atomic_uint used;if(atomic_fetch_add_explicit(&used,1,memory_order_relaxed)<8)LOGI("P40 automatic compute texel variant selected from bound integer view");}
    else fn(cb,x,y,z);
}
static PFN_vkVoidFunction p40_route(const char *name,PFN_vkVoidFunction real){
#define R40(n,f) if(!strcmp(name,#n))return (PFN_vkVoidFunction)f
#define C40(n,f) if(!strcmp(name,#n)){atomic_store(&p40_raw_##n,(PFN_##n)real);return (PFN_vkVoidFunction)f;}
    R40(vkDestroyDevice,p40_destroy_dev);R40(vkCreateDescriptorSetLayout,p40_create_dl);R40(vkDestroyDescriptorSetLayout,p40_destroy_dl);
    R40(vkCreatePipelineLayout,p40_create_pl);R40(vkDestroyPipelineLayout,p40_destroy_pl);R40(vkCreateBufferView,p40_create_view);R40(vkDestroyBufferView,p40_destroy_view);
    R40(vkAllocateDescriptorSets,p40_alloc_ds);R40(vkFreeDescriptorSets,p40_free_ds);R40(vkResetDescriptorPool,p40_reset_dp);R40(vkDestroyDescriptorPool,p40_destroy_dp);
    R40(vkUpdateDescriptorSets,p40_update_ds);R40(vkUpdateDescriptorSetWithTemplate,p40_template_core);R40(vkUpdateDescriptorSetWithTemplateKHR,p40_template_khr);
    R40(vkCreateShaderModule,p40_create_sm);R40(vkDestroyShaderModule,p40_destroy_sm);R40(vkCreateComputePipelines,p40_create_pi);R40(vkDestroyPipeline,p40_destroy_pi);
    R40(vkAllocateCommandBuffers,p40_alloc_cb);R40(vkFreeCommandBuffers,p40_free_cb);R40(vkResetCommandPool,p40_reset_cp);R40(vkDestroyCommandPool,p40_destroy_cp);
    C40(vkBeginCommandBuffer,p40_begin);C40(vkCmdBindPipeline,p40_bind_pi);C40(vkCmdBindDescriptorSets,p40_bind_ds);C40(vkCmdDispatch,p40_dispatch);C40(vkCmdExecuteCommands,p40_execute);
#undef C40
#undef R40
    return real;
}
#undef P40_DESTROY
#undef P40_CFN
#undef P40_CMD
#undef P40_FN
#undef H40
#undef K40
#undef P40_N
