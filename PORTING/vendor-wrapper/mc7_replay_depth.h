/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40.78-R1: restricted camera-depth experiment. No change to original UW
 * color pipelines; retain native depth unless exact shader and scope match.
 */
#pragma once
/* R2: exact, independently specialized screen-to-camera reconstruction. */
enum { MC7_UW_SPEC_INV=19780 };
static uint32_t mc7_uw_fc_ndc_id(uint64_t h){
    switch(h){
    case 0x5eaf3662815ee289ull:return 974;
    case 0xe8168b95c6eede16ull:return 1105;
    case 0x021a26dd10ffbddaull:return 906;
    case 0xdddcd506038cd9b3ull:return 904;
    case 0x462952de692c031eull:return 777;
    default:return 0;
    }
}
/* Captured FC27 lighting modules: direct scalar FMA consumers only. Verify
 * exact module bytes, float constants and use count before specializing. */
static uint32_t *mc7_uw_fc_ndc(const uint32_t *w,size_t nw,size_t *out_n,unsigned *count,uint32_t id,unsigned expected){
    *count=0;if(!w||nw<6||w[0]!=0x07230203u||!id||id>=w[3]||w[3]>=(1u<<22))return NULL;
    uint32_t glsl=0,tf=0,c2=0,cm1=0;size_t decl=0,fn=0,def=0;unsigned uses=0;bool frag=false;
    for(size_t i=5;i<nw;){uint32_t op=w[i]&65535u,n=w[i]>>16;const uint32_t *a=w+i+1;
        if(!n||n>nw-i)return NULL;
        if(op==11&&n>=6&&!memcmp(a+1,"GLSL.std.450",12))glsl=a[0];
        if(op==15&&n>=3&&a[0]==4)frag=true;
        if(op==22&&n==3&&a[1]==32)tf=a[0];
        if(op==71&&n==4&&a[1]==1&&a[2]==MC7_UW_SPEC_INV)return NULL;
        if(!decl&&((op>=19&&op<=39)||(op>=41&&op<=52)||op==59))decl=i;
        if(op==54&&!fn)fn=i;
        if(op==12&&n==8&&a[0]==tf&&a[1]==id&&a[2]==glsl&&a[3]==50){def=i;c2=a[5];cm1=a[6];}
        i+=n;
    }
    if(!frag||!glsl||!tf||!decl||!fn||!def||!c2||!cm1)return NULL;
    bool two=false,minus=false;
    for(size_t i=5;i<nw;){uint32_t op=w[i]&65535u,n=w[i]>>16;const uint32_t *a=w+i+1;
        if(op==43&&n==4&&a[0]==tf){if(a[1]==c2&&a[2]==0x40000000u)two=true;if(a[1]==cm1&&a[2]==0xbf800000u)minus=true;}
        if(i>def&&op==12&&n==8&&a[0]==tf&&a[2]==glsl&&a[3]==50){for(unsigned q=4;q<7;q++)if(a[q]==id)uses++;}
        i+=n;
    }
    if(!two||!minus||uses!=expected)return NULL;
    uint32_t spec=w[3],scaled=spec+1;mc7_uw_vec v={0};
    for(size_t i=0;i<5;i++)mc7_uw_push(&v,w[i]);
    for(size_t i=5;i<nw;){uint32_t op=w[i]&65535u,n=w[i]>>16;const uint32_t *a=w+i+1;
        if(i==decl){uint32_t x[3]={spec,1,MC7_UW_SPEC_INV};mc7_uw_ins(&v,71,x,3);}
        if(i==fn){uint32_t x[3]={tf,spec,0x3f800000u};mc7_uw_ins(&v,50,x,3);}
        mc7_uw_push(&v,w[i]);for(unsigned q=0;q<n-1;q++)mc7_uw_push(&v,i>def&&op==12&&n==8&&a[0]==tf&&a[2]==glsl&&a[3]==50&&q>=4&&a[q]==id?scaled:a[q]);
        if(i==def){uint32_t x[4]={tf,scaled,id,spec};mc7_uw_ins(&v,133,x,4);}i+=n;
    }
    if(v.oom){free(v.w);return NULL;}v.w[3]=scaled+1;*out_n=v.n;*count=1;return v.w;
}

static bool mc7_rd_hash(uint64_t h){
    return h==0x46f8f2037ad8e5baull||h==0xf5a4f2c84e51dc57ull; /* third capture shader w=1, fullscreen */
}
static bool mc7_rd_on(void){
    const char *p=getenv("DM_TEMP"),*e=getenv("MC7_UW_REPLAY_DEPTH");
    return p&&strstr(p,"/0100C49025D3E000")&&(!e||strcmp(e,"0")!=0);
}
static bool mc7_rd_fs_on(void){
    const char *e=getenv("MC7_UW_REPLAY_NDC");return !e||strcmp(e,"0")!=0;
}
static bool mc7_rd_screen(const VkRenderingInfo *ri){
    if(!ri||ri->layerCount!=1||ri->viewMask||ri->renderArea.offset.x||ri->renderArea.offset.y)return false;
    uint32_t w=ri->renderArea.extent.width,h=ri->renderArea.extent.height;
    return (w==1280&&h==720)||(w==640&&h==360)||(w==320&&h==180);
}
static bool mc7_rd_area(const VkRenderingInfo *ri){
    if(!ri||ri->colorAttachmentCount||!ri->pDepthAttachment||!ri->pDepthAttachment->imageView||
       ri->pStencilAttachment||ri->layerCount!=1||ri->viewMask||ri->renderArea.offset.x||ri->renderArea.offset.y)return false;
    uint32_t w=ri->renderArea.extent.width,h=ri->renderArea.extent.height;
    return (w==1280&&h==720)||(w==640&&h==360)||(w==320&&h==180);
}
static bool mc7_rd_format(const VkPipelineRenderingCreateInfo *ri){
    return ri&&ri->colorAttachmentCount==0&&ri->depthAttachmentFormat==VK_FORMAT_D32_SFLOAT&&
        ri->stencilAttachmentFormat==VK_FORMAT_UNDEFINED&&!ri->viewMask;
}
static pthread_mutex_t mc7_rd_mu=PTHREAD_MUTEX_INITIALIZER;
static struct {VkShaderModule m;uint64_t h;} mc7_rd_mod[128];
static void mc7_rd_note(VkShaderModule m,uint64_t h,bool transformed){
    if(!mc7_rd_on()||(!mc7_rd_hash(h)&&!mc7_uw_fc_ndc_id(h))||!m)return;
    LOGI("P43 replay depth candidate shader %016llx transform=%d",(unsigned long long)h,transformed);
    if(!transformed)return;
    pthread_mutex_lock(&mc7_rd_mu);
    for(unsigned i=0;i<128;i++)if(!mc7_rd_mod[i].m||mc7_rd_mod[i].m==m){mc7_rd_mod[i].m=m;mc7_rd_mod[i].h=h;break;}
    pthread_mutex_unlock(&mc7_rd_mu);
}
static void mc7_rd_forget(VkShaderModule m){
    if(!mc7_rd_on())return;
    pthread_mutex_lock(&mc7_rd_mu);
    for(unsigned i=0;i<128;i++)if(mc7_rd_mod[i].m==m){mc7_rd_mod[i].m=VK_NULL_HANDLE;mc7_rd_mod[i].h=0;}
    pthread_mutex_unlock(&mc7_rd_mu);
}
static uint64_t mc7_rd_module(VkShaderModule m){
    uint64_t h=0;pthread_mutex_lock(&mc7_rd_mu);
    for(unsigned i=0;i<128;i++)if(mc7_rd_mod[i].m==m){h=mc7_rd_mod[i].h;break;}
    pthread_mutex_unlock(&mc7_rd_mu);return h;
}
struct mc7_rd_pair{VkPipeline p,t;uint64_t h;bool fs;};
static struct mc7_rd_pair mc7_rd_pairs[1024];
static unsigned mc7_rd_index(VkPipeline p){return (unsigned)(((uint64_t)(uintptr_t)p*0x9e3779b97f4a7c15ull)>>54);}
static _Atomic(PFN_vkDestroyPipeline) mc7_rd_destroy_n;
static struct mc7_rd_pair mc7_rd_pair(VkPipeline p){
    pthread_mutex_lock(&mc7_rd_mu);struct mc7_rd_pair a=mc7_rd_pairs[mc7_rd_index(p)];pthread_mutex_unlock(&mc7_rd_mu);
    return a.p==p?a:(struct mc7_rd_pair){0};
}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_destroy(VkDevice d,VkPipeline p,const VkAllocationCallbacks *a){
    pthread_mutex_lock(&mc7_rd_mu);struct mc7_rd_pair *q=&mc7_rd_pairs[mc7_rd_index(p)];VkPipeline t=VK_NULL_HANDLE;
    if(q->p==p){t=q->t;*q=(struct mc7_rd_pair){0};}pthread_mutex_unlock(&mc7_rd_mu);
    PFN_vkDestroyPipeline f=atomic_load(&mc7_rd_destroy_n);if(f){if(t)f(d,t,a);f(d,p,a);}
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_rd_pipelines(VkDevice d,VkPipelineCache cache,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    VkResult r=mc7_uw_pipelines(d,cache,n,ci,a,out);
    PFN_vkCreateGraphicsPipelines next=atomic_load(&mc7_uw_pipes_next);
    PFN_vkDestroyPipeline destroy=atomic_load(&mc7_rd_destroy_n);
    if(r!=VK_SUCCESS||!next||!destroy||!ci||!out||!n||n>16||!mc7_rd_on())return r;
    for(uint32_t i=0;i<n;i++){
        if(!out[i]||!ci[i].pStages||ci[i].stageCount>2||ci[i].renderPass)continue;
        const VkPipelineRenderingCreateInfo *ri=NULL;
        for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci[i].pNext;p;p=p->pNext)
            if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)ri=(const VkPipelineRenderingCreateInfo *)p;
        int vs=-1,fs=-1;bool other=false;
        for(unsigned j=0;j<ci[i].stageCount;j++){
            VkShaderStageFlagBits st=ci[i].pStages[j].stage;
            if(st==VK_SHADER_STAGE_VERTEX_BIT)vs=(int)j;
            else if(st==VK_SHADER_STAGE_FRAGMENT_BIT)fs=(int)j;
            else other=true;
        }
        if(vs<0||other||!ri||ri->viewMask)continue;
        uint64_t vh=mc7_rd_module(ci[i].pStages[vs].module);
        uint64_t fh=fs>=0?mc7_rd_module(ci[i].pStages[fs].module):0;
        bool depth=mc7_rd_format(ri)&&mc7_rd_hash(vh)&&!(ci[i].pRasterizationState&&ci[i].pRasterizationState->depthBiasEnable);
        bool reconstruct=mc7_rd_fs_on()&&mc7_uw_fc_ndc_id(fh)&&ri->colorAttachmentCount&&ri->pColorAttachmentFormats;
        if(!depth&&!reconstruct)continue;
        /* Match original .78 vertex specialization on colour twins. */
        bool vertex=depth||(reconstruct&&mc7_uw_has(ci[i].pStages[vs].module));
        float k=mc7_uw_k();
        if(!(k>0.3f&&k<1.0f))continue;
        VkSpecializationMapEntry me[2][33];uint8_t data[2][264]={{0}};
        VkSpecializationInfo sp[2];VkPipelineShaderStageCreateInfo st[2];
        memcpy(st,ci[i].pStages,ci[i].stageCount*sizeof(*st));
        bool ok_spec=true;
        for(unsigned j=0;j<2;j++){
            if((j==0&&!vertex)||(j==1&&!reconstruct))continue;
            int ix=j==0?vs:fs;uint32_t sid=j==0?MC7_UW_SPEC:MC7_UW_SPEC_INV;
            float f=j==0?k:1.0f/k;
            const VkSpecializationInfo *o=st[ix].pSpecializationInfo;
            uint32_t ne=o?o->mapEntryCount:0;size_t ds=o?o->dataSize:0;
            if(ne>32||ds>256||(ne&&!o->pMapEntries)||(ds&&!o->pData)){ok_spec=false;break;}
            for(unsigned a0=0;a0<ne;a0++)if(o->pMapEntries[a0].constantID==sid)ok_spec=false;
            if(!ok_spec)break;
            if(ne)memcpy(me[j],o->pMapEntries,ne*sizeof(me[j][0]));
            if(ds)memcpy(data[j],o->pData,ds);
            size_t off=(ds+3)&~(size_t)3;memcpy(data[j]+off,&f,4);
            me[j][ne]=(VkSpecializationMapEntry){sid,(uint32_t)off,4};
            sp[j]=(VkSpecializationInfo){ne+1,me[j],off+4,data[j]};st[ix].pSpecializationInfo=&sp[j];
        }
        if(!ok_spec)continue;
        uint64_t h=reconstruct?fh:vh;
        VkGraphicsPipelineCreateInfo copy=ci[i];copy.pStages=st;copy.flags&=~(VkPipelineCreateFlags)VK_PIPELINE_CREATE_DERIVATIVE_BIT;copy.basePipelineHandle=VK_NULL_HANDLE;copy.basePipelineIndex=-1;
        VkPipeline t=VK_NULL_HANDLE;VkResult tr=next(d,cache,1,&copy,a,&t);
        if(tr!=VK_SUCCESS||!t){if(t)destroy(d,t,a);LOGI("P43 replay depth twin failed %016llx result=%d",(unsigned long long)h,tr);continue;}
        pthread_mutex_lock(&mc7_rd_mu);struct mc7_rd_pair *q=&mc7_rd_pairs[mc7_rd_index(out[i])];bool ok=!q->p;
        if(ok){*q=(struct mc7_rd_pair){out[i],t,h,reconstruct};}
        pthread_mutex_unlock(&mc7_rd_mu);
        if(!ok)destroy(d,t,a);else LOGI("P43 R2 %s twin ready %016llx k=%.4f",reconstruct?"NDC":"depth",(unsigned long long)h,k);
    }
    return r;
}
struct mc7_rd_cb{VkCommandBuffer cb;VkPipeline bound,eff;bool screen,colour,render;uint32_t w,h;};
static _Thread_local struct mc7_rd_cb mc7_rd_tls[16];
static _Thread_local unsigned mc7_rd_rr;
static struct mc7_rd_cb *mc7_rd_state(VkCommandBuffer cb){
    for(unsigned i=0;i<16;i++)if(mc7_rd_tls[i].cb==cb)return &mc7_rd_tls[i];
    struct mc7_rd_cb *s=&mc7_rd_tls[mc7_rd_rr++&15u];*s=(struct mc7_rd_cb){.cb=cb};return s;
}
static _Atomic(PFN_vkCmdBindPipeline) mc7_rd_bind_n;
static void mc7_rd_log(struct mc7_rd_cb *s,struct mc7_rd_pair p,bool used){
    if(!s->render||!p.p)return;
    static atomic_uint n;unsigned i=atomic_fetch_add(&n,1);
    if(i<256)LOGI("P43 R2 %s use %016llx area=%ux%u camera=%d twin=%d",p.fs?"NDC":"depth",(unsigned long long)p.h,s->w,s->h,p.fs?s->colour:s->screen,used);
}
static void mc7_rd_settle(VkCommandBuffer cb,struct mc7_rd_cb *s){
    if(!s->bound)return;
    struct mc7_rd_pair p=mc7_rd_pair(s->bound);
    VkPipeline t=(p.fs?s->colour:s->screen)&&p.t?p.t:s->bound;
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_rd_bind_n);
    if(b&&t!=s->eff){b(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,t);s->eff=t;}
    mc7_rd_log(s,p,t!=s->bound);
}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_rd_bind_n);if(!b)return;
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS){b(cb,bp,p);return;}
    struct mc7_rd_cb *s=mc7_rd_state(cb);struct mc7_rd_pair q=mc7_rd_pair(p);
    VkPipeline t=(q.fs?s->colour:s->screen)&&q.t?q.t:p;b(cb,bp,t);s->bound=p;s->eff=t;mc7_rd_log(s,q,t!=p);
}
static _Atomic(PFN_vkCmdBeginRendering) mc7_rd_br_n,mc7_rd_brk_n;
static void mc7_rd_begin(VkCommandBuffer cb,const VkRenderingInfo *ri){
    struct mc7_rd_cb *s=mc7_rd_state(cb);s->render=true;s->screen=mc7_rd_area(ri);s->colour=mc7_rd_screen(ri)&&ri->colorAttachmentCount>0;
    s->w=ri?ri->renderArea.extent.width:0;s->h=ri?ri->renderArea.extent.height:0;mc7_rd_settle(cb,s);
}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_br(VkCommandBuffer cb,const VkRenderingInfo *ri){atomic_load(&mc7_rd_br_n)(cb,ri);mc7_rd_begin(cb,ri);}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_brk(VkCommandBuffer cb,const VkRenderingInfo *ri){atomic_load(&mc7_rd_brk_n)(cb,ri);mc7_rd_begin(cb,ri);}
static _Atomic(PFN_vkCmdEndRendering) mc7_rd_er_n,mc7_rd_erk_n;
static void mc7_rd_end(VkCommandBuffer cb){struct mc7_rd_cb *s=mc7_rd_state(cb);s->screen=false;s->colour=false;s->render=false;mc7_rd_settle(cb,s);}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_er(VkCommandBuffer cb){atomic_load(&mc7_rd_er_n)(cb);mc7_rd_end(cb);}
static VKAPI_ATTR void VKAPI_CALL mc7_rd_erk(VkCommandBuffer cb){atomic_load(&mc7_rd_erk_n)(cb);mc7_rd_end(cb);}
static _Atomic(PFN_vkBeginCommandBuffer) mc7_rd_bc_n;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_rd_bc(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    VkResult r=atomic_load(&mc7_rd_bc_n)(cb,bi);if(r==VK_SUCCESS)*mc7_rd_state(cb)=(struct mc7_rd_cb){.cb=cb};return r;
}
static PFN_vkVoidFunction mc7_rd_route(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||!mc7_rd_on())return f;
#define RD(n,fn,ptr) if(!strcmp(name,#n)){atomic_store(&ptr,(PFN_##n)f);return (PFN_vkVoidFunction)fn;}
    RD(vkDestroyPipeline,mc7_rd_destroy,mc7_rd_destroy_n)
    RD(vkCmdBindPipeline,mc7_rd_bind,mc7_rd_bind_n)
    RD(vkCmdBeginRendering,mc7_rd_br,mc7_rd_br_n)
    RD(vkCmdBeginRenderingKHR,mc7_rd_brk,mc7_rd_brk_n)
    RD(vkCmdEndRendering,mc7_rd_er,mc7_rd_er_n)
    RD(vkCmdEndRenderingKHR,mc7_rd_erk,mc7_rd_erk_n)
    RD(vkBeginCommandBuffer,mc7_rd_bc,mc7_rd_bc_n)
#undef RD
    return f;
}
