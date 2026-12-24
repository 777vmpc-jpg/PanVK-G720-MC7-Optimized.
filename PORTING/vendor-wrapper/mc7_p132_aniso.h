/* SPDX-License-Identifier: GPL-3.0-or-later
 * P132 (118.40.203): how many places along a slanted surface one texture read may average.
 *
 * FC 27's pixel shaders for players, crowd and grass read 25 to 71 textures a pixel, Sparking! ZERO's scene does the same with fewer; none of the runs says which
 * anisotropy the games ask for, and the host hands it on as it is. On a Mali each further step is another whole read. Counted here by value, and held at 4 in FC 27
 * and in Sparking! ZERO. Only the count changes: filters, mip levels and bias stay the game's, so what is seen from the front is the same texel for texel; ground seen at a
 * flat angle, far away, can be a little softer where the game asked for more than 4. MC7_ANISO=<2..16> another limit, 0 the game's own. */
#ifndef MC7_P132_ANISO_H
#define MC7_P132_ANISO_H
static _Atomic(PFN_vkCreateSampler) p132_n_cs;
static atomic_uint p132_seen[5],p132_made;                     /* by what was asked: none, to 2, to 4, to 8, more */
static float p132_limit(const char *e){                        /* 0: none */
    if(!e||!*e)return 4.0f;
    char *end=NULL;const long v=strtol(e,&end,10);
    if(end==e||*end)return 4.0f;
    return v<=0?0.0f:v<2?2.0f:v>16?16.0f:(float)v;
}
static bool p132_cut(VkSamplerCreateInfo *c,float limit){if(!c->anisotropyEnable||limit<=0||!(c->maxAnisotropy>limit))return false;c->maxAnisotropy=limit;return true;}
static VKAPI_ATTR VkResult VKAPI_CALL p132_sampler(VkDevice dev,const VkSamplerCreateInfo *ci,const VkAllocationCallbacks *a,VkSampler *out){
    PFN_vkCreateSampler f=atomic_load_explicit(&p132_n_cs,memory_order_relaxed);
    if(!ci)return f(dev,ci,a,out);
    static _Atomic float limit=-1;float l=atomic_load(&limit);if(l<0){l=p132_limit(getenv("MC7_ANISO"));atomic_store(&limit,l);}
    const float w=ci->anisotropyEnable?ci->maxAnisotropy:0;
    atomic_fetch_add(&p132_seen[w<=1?0:w<=2?1:w<=4?2:w<=8?3:4],1);
    VkSamplerCreateInfo c=*ci;const VkResult r=f(dev,p132_cut(&c,l)?&c:ci,a,out);
    const unsigned n=atomic_fetch_add(&p132_made,1)+1;
    if(n==1||(n>=16&&!(n&(n-1))))LOGI("P132 samplers: %u; asked for anisotropy: none %u, up to 2 %u, up to 4 %u, up to 8 %u, more %u; held at %.0f (MC7_ANISO, 0 the game's own)",n,
        atomic_load(&p132_seen[0]),atomic_load(&p132_seen[1]),atomic_load(&p132_seen[2]),atomic_load(&p132_seen[3]),atomic_load(&p132_seen[4]),(double)l);
    return r;
}
/* The first device's entry point; another one keeps its own. */
static PFN_vkVoidFunction p132_wrap(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||strcmp(name,"vkCreateSampler"))return f;
    PFN_vkCreateSampler none=NULL,t=(PFN_vkCreateSampler)f;
    return atomic_compare_exchange_strong(&p132_n_cs,&none,t)||none==t?(PFN_vkVoidFunction)p132_sampler:f;
}
#endif
