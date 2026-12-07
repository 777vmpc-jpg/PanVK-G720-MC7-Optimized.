/* SPDX-License-Identifier: GPL-3.0-or-later
 * P42 (118.40.78): ultrawide test (the UW driver copy; MC7_UW=1 in the
 * normal one). The game draws its 16:9 view; here the 3D view is squeezed
 * across so a wider field fits in the same picture, and the host's
 * "Stretch to screen" widens it back: the full screen, the right shapes.
 *
 *  - A vertex shader that reads vertex attributes and transforms them
 *    (the work of 12 or more float multiplies / adds, a dot product
 *    counting 4 and a matrix product 16) gets, before each
 *    return of its entry point, gl_Position.x *= k, k a specialization
 *    constant (SpecId 19779) that is 1.0 unless a pipeline sets it. Full-
 *    screen passes (no attributes, or a position barely computed) keep
 *    their place.
 *  - A pipeline with such a vertex shader, no geometry or tessellation
 *    stage, and a colour target or a depth target with stencil (shadow maps
 *    are depth only, without stencil) gets k = (16 / 9) / screen aspect.
 *  - The screen aspect is the swapchain's (MC7_UW_ASPECT=w:h sets it).
 * What the game computes from its own 16:9 camera does not follow: objects
 * past the old edges are culled by the game, and effects that rebuild
 * positions from depth (shadows on the ground, reflections, TAA history)
 * are off toward the sides. A test, not a fix. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

enum { MC7_UW_SPEC=19779, MC7_UW_MODS=4096 };
#ifndef MC7_UW_BUILD
#define MC7_UW_BUILD 0
#endif
static int mc7_uw_on(void){
    /* Never double-project when the exact user-confirmed native plan is supplied.
     * No early environment injection: loader owns camera setup. */
    const char *plan=getenv("DM_ASPECT_PLAN");
    if(plan&&!strcmp(plan,"464512b32a94dd3b6517a5b5d711d0d0,ratio_fmov,m0x9969014,2a7340bd;464512b32a94dd3b6517a5b5d711d0d0,ratio_movz,m0x9969028,28c79152;464512b32a94dd3b6517a5b5d711d0d0,ratio_movk,m0x996902c,68fca772;464512b32a94dd3b6517a5b5d711d0d0,ratio_movz,m0x9969044,28c79152;464512b32a94dd3b6517a5b5d711d0d0,ratio_movk,m0x9969048,68fca772"))return 0;
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_UW");
    if(!e&&!getenv("DM_TEMP")&&!getenv("DM_BUILD_COMMIT"))return 0;
    v=e?strcmp(e,"0")!=0:MC7_UW_BUILD;
    atomic_store(&on,v);
    LOGI("P42 ultrawide test (3D view squeezed for Stretch to screen): %s (MC7_UW=0/1)",v?"on":"off");
    return v;
}
static _Atomic uint32_t mc7_uw_aspect_bits;   /* float bits of the screen's long / short side */
static float mc7_uw_k(void){
    float a=0.0f;
    const char *e=getenv("MC7_UW_ASPECT");int w=0,h=0;
    if(e&&sscanf(e,"%d:%d",&w,&h)==2&&w>0&&h>0)a=(float)w/(float)h;
    if(a<=0.0f){uint32_t b=atomic_load(&mc7_uw_aspect_bits);memcpy(&a,&b,4);}
    if(!(a>0.5f))a=20.0f/9.0f;
    if(a<1.0f)a=1.0f/a;
    float k=(16.0f/9.0f)/a;
    return k>0.3f&&k<1.0f?k:1.0f;
}
/* ---------- the vertex shader pass ---------- */
typedef struct { uint32_t *w; size_t n,cap; bool oom; } mc7_uw_vec;
static void mc7_uw_push(mc7_uw_vec *v,uint32_t x){
    if(v->oom)return;
    if(v->n==v->cap){size_t c=v->cap?v->cap*2:4096;uint32_t *p=realloc(v->w,c*4);if(!p){v->oom=true;return;}v->w=p;v->cap=c;}
    v->w[v->n++]=x;
}
static void mc7_uw_ins(mc7_uw_vec *v,uint32_t op,const uint32_t *o,unsigned n){
    mc7_uw_push(v,((uint32_t)(n+1)<<16)|op);for(unsigned i=0;i<n;i++)mc7_uw_push(v,o[i]);
}
/* malloc'd module with the squeeze, or NULL (not a transforming vertex shader). */
static uint32_t *mc7_uw_vs(const uint32_t *w,size_t nw,size_t *out_n){
    if(!w||nw<6||w[0]!=0x07230203u)return NULL;
    uint32_t bound=w[3];if(!bound||bound>(1u<<22))return NULL;
    uint32_t entry_fn=0,pos_var=0,pos_struct=0,pos_member=0,t_float=0,t_v4=0,t_int=0;
    size_t first_fn=0,first_decl=0;int ops=0;bool inputs=false,spec_used=false;
    uint8_t *loc=calloc(bound,1),*isin=calloc(bound,1);uint32_t *ptr_pointee=calloc(bound,4),*ptr_sc=calloc(bound,4),*var_ptr=calloc(bound,4);
    uint32_t *out=NULL;
    if(!loc||!isin||!ptr_pointee||!ptr_sc||!var_ptr)goto done;
    for(size_t i=5;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(!len||i+len>nw)goto done;
        switch(op){
        case 15: if(len>=3&&a[0]==0&&!entry_fn)entry_fn=a[1];break;                         /* OpEntryPoint Vertex */
        case 71: if(len>=3&&a[0]<bound){
                     if(a[1]==30)loc[a[0]]=1;                                              /* Location */
                     if(a[1]==11&&len>=4&&a[2]==0)pos_var=a[0];                            /* BuiltIn Position */
                     if(a[1]==1&&len>=4&&a[2]==MC7_UW_SPEC)spec_used=true;}               /* SpecId taken */
                 break;
        case 72: if(len>=5&&a[2]==11&&a[3]==0){pos_struct=a[0];pos_member=a[1];}break;    /* OpMemberDecorate BuiltIn Position */
        case 22: if(len>=3&&a[1]==32&&!t_float)t_float=a[0];break;
        case 21: if(len>=4&&a[1]==32&&!t_int)t_int=a[0];break;
        case 23: if(len>=4&&t_float&&a[1]==t_float&&a[2]==4&&!t_v4)t_v4=a[0];break;
        case 32: if(len>=4&&a[0]<bound){ptr_sc[a[0]]=a[1];ptr_pointee[a[0]]=a[2];}break;
        case 59: if(len>=4&&a[1]<bound){var_ptr[a[1]]=a[0];if(a[2]==1)isin[a[1]]=1;}break;
        case 54: if(!first_fn)first_fn=i;break;
        case 129: case 133: case 142: ops++;break;                                         /* FAdd FMul VxS */
        case 148: ops+=4;break;                                                            /* Dot */
        case 144: case 145: ops+=16;break;                                                 /* VxM MxV */
        case 12: if(len>=5&&a[3]==50)ops++;break;                                          /* GLSL.std.450 Fma */
        default:break;
        }
        if(!first_fn&&!first_decl&&((op>=19&&op<=39)||(op>=41&&op<=52)||op==59))first_decl=i;
        i+=len;
    }
    for(uint32_t id=0;id<bound;id++)if(isin[id]&&loc[id]){inputs=true;break;}
    if(!entry_fn||!first_fn||!first_decl||!t_float||!t_v4||!inputs||ops<12||spec_used)goto done;
    /* the position: a vec4 output variable, or a member of an output block */
    uint32_t block_var=0;
    if(pos_var){
        uint32_t pt=var_ptr[pos_var];
        if(!pt||ptr_sc[pt]!=3||ptr_pointee[pt]!=t_v4)goto done;
    }else if(pos_struct){
        for(uint32_t id=0;id<bound&&!block_var;id++){uint32_t pt=var_ptr[id];if(pt&&ptr_sc[pt]==3&&ptr_pointee[pt]==pos_struct)block_var=id;}
        if(!block_var)goto done;
    }else goto done;
    uint32_t next=bound;
    uint32_t k=next++,p_out_v4=0,c_member=0,new_int=0;
    if(block_var){
        p_out_v4=next++;
        if(!t_int)new_int=t_int=next++;
        c_member=next++;
    }
    mc7_uw_vec v={0};
    for(size_t i=0;i<5;i++)mc7_uw_push(&v,w[i]);
    bool in_entry=false;
    for(size_t i=5;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(i==first_decl){uint32_t o[3]={k,1,MC7_UW_SPEC};mc7_uw_ins(&v,71,o,3);}                       /* OpDecorate SpecId */
        if(i==first_fn){
            { uint32_t o[3]={t_float,k,0x3f800000u};mc7_uw_ins(&v,50,o,3); }                             /* OpSpecConstant 1.0 */
            if(block_var){
                { uint32_t o[3]={p_out_v4,3,t_v4};mc7_uw_ins(&v,32,o,3); }                               /* OpTypePointer Output vec4 */
                if(new_int){uint32_t o[3]={new_int,32,0};mc7_uw_ins(&v,21,o,3);}
                { uint32_t o[3]={t_int,c_member,pos_member};mc7_uw_ins(&v,43,o,3); }
            }
        }
        if(op==54&&len>=3)in_entry=a[1]==entry_fn;
        if(op==253&&in_entry){                                                                          /* OpReturn */
            uint32_t ptr=pos_var;
            if(block_var){ptr=next++;uint32_t o[4]={p_out_v4,ptr,block_var,c_member};mc7_uw_ins(&v,65,o,4);}
            uint32_t p=next++,x=next++,xs=next++,p2=next++;
            { uint32_t o[3]={t_v4,p,ptr};mc7_uw_ins(&v,61,o,3); }
            { uint32_t o[4]={t_float,x,p,0};mc7_uw_ins(&v,81,o,4); }
            { uint32_t o[4]={t_float,xs,x,k};mc7_uw_ins(&v,133,o,4); }
            { uint32_t o[5]={t_v4,p2,xs,p,0};mc7_uw_ins(&v,82,o,5); }
            { uint32_t o[2]={ptr,p2};mc7_uw_ins(&v,62,o,2); }
        }
        for(uint32_t q=0;q<len;q++)mc7_uw_push(&v,w[i+q]);
        i+=len;
    }
    if(v.oom){free(v.w);goto done;}
    v.w[3]=next;out=v.w;*out_n=v.n;
done:
    free(loc);free(isin);free(ptr_pointee);free(ptr_sc);free(var_ptr);
    return out;
}
/* ---------- modules that carry the constant ---------- */
static VkShaderModule mc7_uw_mods[MC7_UW_MODS];
static pthread_mutex_t mc7_uw_mu=PTHREAD_MUTEX_INITIALIZER;
static void mc7_uw_remember(VkShaderModule m){
    if(!m)return;
    pthread_mutex_lock(&mc7_uw_mu);
    unsigned h=(unsigned)(((uint64_t)(uintptr_t)m*0x9e3779b97f4a7c15ull)>>52)&(MC7_UW_MODS-1);
    for(unsigned i=0;i<MC7_UW_MODS;i++,h=(h+1)&(MC7_UW_MODS-1))if(!mc7_uw_mods[h]||mc7_uw_mods[h]==m){mc7_uw_mods[h]=m;break;}
    pthread_mutex_unlock(&mc7_uw_mu);
}
static bool mc7_uw_has(VkShaderModule m){
    if(!m)return false;
    bool r=false;pthread_mutex_lock(&mc7_uw_mu);
    unsigned h=(unsigned)(((uint64_t)(uintptr_t)m*0x9e3779b97f4a7c15ull)>>52)&(MC7_UW_MODS-1);
    for(unsigned i=0;i<MC7_UW_MODS;i++,h=(h+1)&(MC7_UW_MODS-1)){if(!mc7_uw_mods[h])break;if(mc7_uw_mods[h]==m){r=true;break;}}
    pthread_mutex_unlock(&mc7_uw_mu);return r;
}
/* (backward-shift delete keeps the probe chains whole) */
static void mc7_uw_forget(VkShaderModule m){
    if(!m)return;
    pthread_mutex_lock(&mc7_uw_mu);
    unsigned h=(unsigned)(((uint64_t)(uintptr_t)m*0x9e3779b97f4a7c15ull)>>52)&(MC7_UW_MODS-1);
    for(unsigned i=0;i<MC7_UW_MODS;i++,h=(h+1)&(MC7_UW_MODS-1)){
        if(!mc7_uw_mods[h])break;
        if(mc7_uw_mods[h]==m){
            unsigned j=h;mc7_uw_mods[j]=VK_NULL_HANDLE;
            for(unsigned s=(j+1)&(MC7_UW_MODS-1);mc7_uw_mods[s];s=(s+1)&(MC7_UW_MODS-1)){
                unsigned home=(unsigned)(((uint64_t)(uintptr_t)mc7_uw_mods[s]*0x9e3779b97f4a7c15ull)>>52)&(MC7_UW_MODS-1);
                if(((s-home)&(MC7_UW_MODS-1))>=((s-j)&(MC7_UW_MODS-1))){mc7_uw_mods[j]=mc7_uw_mods[s];mc7_uw_mods[s]=VK_NULL_HANDLE;j=s;}
            }
            break;
        }
    }
    pthread_mutex_unlock(&mc7_uw_mu);
}
/* ---------- pipelines ---------- */
static _Atomic(PFN_vkCreateGraphicsPipelines) mc7_uw_pipes_next;
static bool mc7_uw_fmt_stencil(VkFormat f){
    return f==VK_FORMAT_S8_UINT||f==VK_FORMAT_D16_UNORM_S8_UINT||f==VK_FORMAT_D24_UNORM_S8_UINT||f==VK_FORMAT_D32_SFLOAT_S8_UINT;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines next=atomic_load(&mc7_uw_pipes_next);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    if(!ci||!n||n>16||mc7_uw_on()<=0)return next(dev,cache,n,ci,a,out);
    VkGraphicsPipelineCreateInfo info[16];VkPipelineShaderStageCreateInfo st[16][8];
    VkSpecializationInfo sp[16];VkSpecializationMapEntry me[16][33];uint8_t data[16][264];
    float k=mc7_uw_k();bool any=false;
    static atomic_uint_fast64_t squeezed,kept;
    for(uint32_t i=0;i<n;i++){
        info[i]=ci[i];
        if(!ci[i].pStages||ci[i].stageCount>8)continue;
        int vs=-1;bool other=false;
        for(uint32_t s=0;s<ci[i].stageCount;s++){
            VkShaderStageFlagBits b=ci[i].pStages[s].stage;
            if(b==VK_SHADER_STAGE_VERTEX_BIT)vs=(int)s;
            if(b&(VK_SHADER_STAGE_GEOMETRY_BIT|VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT|VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT))other=true;
        }
        if(vs<0||other||!mc7_uw_has(ci[i].pStages[vs].module))continue;
        const VkPipelineRenderingCreateInfo *ri=NULL;
        for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci[i].pNext;p;p=p->pNext)
            if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)ri=(const VkPipelineRenderingCreateInfo *)p;
        bool scene=ri?(ri->colorAttachmentCount>0||ri->stencilAttachmentFormat!=VK_FORMAT_UNDEFINED||mc7_uw_fmt_stencil(ri->depthAttachmentFormat)):
                      ci[i].renderPass!=VK_NULL_HANDLE;
        if(!scene){atomic_fetch_add_explicit(&kept,1,memory_order_relaxed);continue;}
        const VkSpecializationInfo *old=ci[i].pStages[vs].pSpecializationInfo;
        uint32_t ne=old?old->mapEntryCount:0;size_t ds=old?old->dataSize:0;
        if(ne>32||ds>256||(ne&&!old->pMapEntries)||(ds&&!old->pData))continue;
        bool taken=false;for(uint32_t e=0;e<ne;e++)if(old->pMapEntries[e].constantID==MC7_UW_SPEC)taken=true;
        if(taken)continue;
        if(ne)memcpy(me[i],old->pMapEntries,ne*sizeof(VkSpecializationMapEntry));
        if(ds)memcpy(data[i],old->pData,ds);
        size_t off=(ds+3)&~(size_t)3;
        memcpy(data[i]+off,&k,4);
        me[i][ne]=(VkSpecializationMapEntry){.constantID=MC7_UW_SPEC,.offset=(uint32_t)off,.size=4};
        sp[i]=(VkSpecializationInfo){.mapEntryCount=ne+1,.pMapEntries=me[i],.dataSize=off+4,.pData=data[i]};
        memcpy(st[i],ci[i].pStages,ci[i].stageCount*sizeof(VkPipelineShaderStageCreateInfo));
        st[i][vs].pSpecializationInfo=&sp[i];
        info[i].pStages=st[i];any=true;
        uint64_t q=atomic_fetch_add_explicit(&squeezed,1,memory_order_relaxed)+1;
        if(q==1||q==100||q==1000)LOGI("P42 ultrawide test: %llu pipelines squeezed (k %.4f), %llu left as drawn (no colour target, depth without stencil)",
            (unsigned long long)q,k,(unsigned long long)atomic_load(&kept));
    }
    return next(dev,cache,n,any?info:ci,a,out);
}
/* ---------- the screen's shape ---------- */
static _Atomic(PFN_vkCreateSwapchainKHR) mc7_uw_swap_next;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_swapchain(VkDevice dev,const VkSwapchainCreateInfoKHR *ci,const VkAllocationCallbacks *a,VkSwapchainKHR *out){
    PFN_vkCreateSwapchainKHR next=atomic_load(&mc7_uw_swap_next);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    if(ci&&ci->imageExtent.width&&ci->imageExtent.height){
        float w=(float)ci->imageExtent.width,h=(float)ci->imageExtent.height,r=w>h?w/h:h/w;
        uint32_t b;memcpy(&b,&r,4);
        if(atomic_exchange(&mc7_uw_aspect_bits,b)!=b)LOGI("P42 ultrawide test: screen %ux%u, aspect %.4f, squeeze k %.4f",
            ci->imageExtent.width,ci->imageExtent.height,r,mc7_uw_k());
    }
    return next(dev,ci,a,out);
}
