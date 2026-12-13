#!/usr/bin/env python3
"""Experimental atomic-preserving lowering for compute shaders on ARM Vulkan.
Every converted shader and its descriptor records are planned together.
Unsupported entries retain the original modules and binding records.
"""
from pathlib import Path
import sys,shutil,json
p,o=map(lambda x:Path(x).resolve(),sys.argv[1:3])
v=p/'dm/gfx/vk_android'
j=p/'android/app/src/main/java/dev/nxnative/android'
def once(s,old,new):
    assert s.count(old)==1,(old,s.count(old))
    return s.replace(old,new,1)
shutil.copyfile(Path(__file__).parent/'atomic/mc7_atomic_ssbo.h',v/'mc7_atomic_ssbo.h')
f=v/'vka_shader.c'
s=f.read_text()
anchor='static uint32_t *lib_words(const vka_shlib *L, const dmsh_vk_entry *e, const dmsh_vk_module *m, size_t *nb, char *err, size_t errn) {'
planner=r'''
#include "mc7_atomic_ssbo.h"
// MC7 atomic lighting: experimental, restart-only. One direct scalar
// R32 atomic-only storage texel binding in a compute entry at a time.
// All variants must accept the same transformation. Never alter an
// existing tabpool/csimg entry's records.
typedef struct mc7_as_plan {
    const vka_shlib *lib;
    const dmsh_vk_entry *entry;
    dmsh_vk_bind *binds;
    unsigned binding;
    struct mc7_as_plan *next;
} mc7_as_plan;
static pthread_mutex_t mc7_as_mu=PTHREAD_MUTEX_INITIALIZER;
static mc7_as_plan *mc7_as_plans;
static const mc7_as_plan *mc7_as_find(const vka_shlib *L,const dmsh_vk_entry *e) {
    const char *on=getenv("DM_VK_MC7_ATOMIC_SSBO");
    if(!on||strcmp(on,"1")||!e||e->stage!=DMSH_VK_STAGE_CS||
       V.driver_id!=VK_DRIVER_ID_ARM_PROPRIETARY) return NULL;
    uint64_t texal=V.props.limits.minTexelBufferOffsetAlignment;
    if(!texal||V.sb_align>texal||
       (uint64_t)V.props.limits.maxTexelBufferElements*4u>V.props.limits.maxStorageBufferRange)
        return NULL;
    pthread_mutex_lock(&mc7_as_mu);
    for(mc7_as_plan *q=mc7_as_plans;q;q=q->next)
        if(q->lib==L&&q->entry==e){pthread_mutex_unlock(&mc7_as_mu);return q->binds?q:NULL;}
    mc7_as_plan *q=calloc(1,sizeof *q);
    if(!q){pthread_mutex_unlock(&mc7_as_mu);return NULL;}
    q->lib=L;q->entry=e;
    q->next=mc7_as_plans;mc7_as_plans=q;
    const dmsh_vk_bind *orig=vka_shlib_binds(L,e);
    int chosen=-1;
    for(unsigned i=0;i<e->bind_count;i++){
        const dmsh_vk_bind *b=&orig[i];
        if(b->desc!=VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER||!(b->flags&DMSH_VK_BF_ATOMIC))continue;
        if(chosen>=0||b->set!=DMSH_VK_SET_DRAW||b->count>1||
            (b->kind!=DMSH_VK_KIND_IMG&&b->kind!=DMSH_VK_KIND_IMG_UBO)||
            (b->flags&DMSH_VK_BF_NOSLOT)){chosen=-1;break;}
        chosen=(int)i;
    }
    if(chosen>=0){
        unsigned total=0,variants=0;
        q->binding=orig[chosen].binding;
        int good=1;
        for(unsigned k=0;k<=DMSH_VK_MOD_SHUFFLE_LDS;k++){
            const dmsh_vk_module *m=vka_shlib_module(L,e,k);
            if(!m)continue;
            size_t nb=0,out_n=0;unsigned sites=0;char err[96];
            uint32_t *w=vka_shlib_spirv(L,m,&nb,err,sizeof err);
            uint32_t *out=w?mc7_atomic_ssbo_lower(w,nb/4,DMSH_VK_SET_DRAW,q->binding,&out_n,&sites):NULL;
            free(w);
            if(!out){good=0;break;}
            free(out);total+=sites;variants++;
        }
        if(good&&total&&variants){
            q->binds=malloc(e->bind_count*sizeof *q->binds);
            if(q->binds){
                memcpy(q->binds,orig,e->bind_count*sizeof *q->binds);
                q->binds[chosen].desc=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                static _Atomic unsigned n;
                unsigned k=atomic_fetch_add(&n,1)+1;
                if(k<=32||!(k&(k-1)))
                    VLOG("MC7 atomic SSBO: shader %016llx binding %u, %u native atomics in %u variants; original guest bytes retained",(unsigned long long)e->key,q->binding,total,variants);
            }
        }
    }
    pthread_mutex_unlock(&mc7_as_mu);
    return q->binds?q:NULL;
}
'''
s=once(s,anchor,planner+'\n'+anchor)
# Do not combine with other ABI-changing plans in the same entry.
marker='    if (w && V.memu && e && e->stage == DMSH_VK_STAGE_FS'
assert s.count(marker)==1
s=s.replace(marker,'''    if(w&&!tp&&!ci){
        const mc7_as_plan *plan=mc7_as_find(L,e);
        if(plan){
            size_t on=0;unsigned sites=0;
            uint32_t *nw=mc7_atomic_ssbo_lower(w,*nb/4,DMSH_VK_SET_DRAW,plan->binding,&on,&sites);
            if(!nw){free(w);snprintf(err,errn,"MC7 atomic descriptor plan mismatch");return NULL;}
            free(w);w=nw;*nb=on*4;
        }
    }
'''+marker,1)
marker='        const dmsh_vk_module *m = why ? NULL : vka_shlib_module(L, e, DMSH_VK_MOD_BASE);'
assert s.count(marker)==1
s=s.replace(marker,'''        if(!why&&s->e==e&&s->b==vka_shlib_binds(L,e)){
            const mc7_as_plan *plan=mc7_as_find(L,e);
            if(plan){s->b=plan->binds;s->chash^=UINT64_C(0x4d433741544f4d31);}
        }
'''+marker,1)
f.write_text(s)
# Bind the exact same VkBuffer / bytes as the original typed view. Preserve
# ownership and upload tracking. No scratch copy of a writable buffer.
f=v/'vka_draw.c'
s=f.read_text()
anchor='            case VKA_R_BUF: ok = storage ? ssbo_desc(r[i].addr, r[i].size, bi) : ubo_desc(r[i].addr, r[i].size, bi);'
assert s.count(anchor)==1
s=s.replace(anchor,r'''            case VKA_R_IMG: case VKA_R_TBUF: {
                // MC7: only a planned atomic-only texel binding has this
                // combination of resource kind and STORAGE_BUFFER descriptor.
                uint64_t addr=0,bytes=0;uint32_t texel=0;VkFormat fmt=VK_FORMAT_UNDEFINED;
                int want=r[i].dim&DMSH_VK_DIM_SINT?2:r[i].dim&DMSH_VK_DIM_UINT?1:0;
                VkBuffer buf=VK_NULL_HANDLE;VkDeviceSize off=0;
                ok=storage&&(r[i].flags&DMSH_VK_BF_ATOMIC)&&r[i].tid&&
                    vka_tex_id_tbuf_rec(r[i].tid,want,1,&addr,&bytes,&fmt,&texel)&&
                    texel==4&&(fmt==VK_FORMAT_R32_UINT||fmt==VK_FORMAT_R32_SINT);
                if(ok){
                    uint64_t mx=(uint64_t)V.props.limits.maxTexelBufferElements*4u;
                    if(bytes>mx)bytes=mx;
                    uint64_t run=vka_gpu_addr_run(addr,bytes,&buf,&off);
                    ok=bytes&&buf&&run>=bytes&&(!V.sb_align||!(off%V.sb_align))&&
                        bytes<=V.props.limits.maxStorageBufferRange;
                }
                if(ok){
                    vka_tex_gw_sync_cpu_to_gpu_src(addr,bytes,1,M6E_SRC_TBUF);
                    vka_tex_gw_tbuf(addr,bytes);
                    *bi=(VkDescriptorBufferInfo){buf,off,bytes};
                    g_w.ad[k]=addr;
                }else{
                    // Never bind a truncated or unrelated memory range to
                    // an atomic operation. Original mode stays selectable.
                    static _Atomic unsigned refused;
                    if(atomic_fetch_add(&refused,1)<8)
                        VRED("MC7 atomic SSBO refused runtime range, shader %016llx binding %u", (unsigned long long)sh->key,r[i].binding);
                    return 0;
                }
                break; }
'''+anchor,1)
# The converted storage buffer is not an image allocation or an image
# alias. Keep it out of both preparation and the post-dispatch image list.
a='r[i].desc == VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER || r[i].desc == VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER) continue;'
s=once(s,a,'r[i].desc == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER || '+a)
a='g_wk.r[5][i].desc != VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER /* PEANUTS: no image */'
s=once(s,a,'g_wk.r[5][i].desc != VK_DESCRIPTOR_TYPE_STORAGE_BUFFER && '+a)
f.write_text(s)
# UI in the graphics group, disabled until validated on real Mali. Existing
# profile, quality and signing preferences are not changed.
f=j/'Mc7MaliOptions.java';s=f.read_text()
anchor='    static void graphics(Activity a,String id,Consumer<Ui.Setting> add,Runnable refresh) {'
assert s.count(anchor)==1
s=s.replace(anchor,anchor+'''
        flag(a,id,add,"mc7_atomic_ssbo","Atomic lighting (experimental)","Iluminação atômica (experimental)","R32 compute shaders only; preserves native atomics; restart required","Shaders de computação R32 compatíveis; mantém operações atômicas; requer reinício",false);''')
anchor='        boolean fc="0100C49025D3E000".equals(id);'
s=once(s,anchor,anchor+'\n        put(env,"DM_VK_MC7_ATOMIC_SSBO",get(c,id,"mc7_atomic_ssbo",0));')
f.write_text(s)
f=j/'Prefs.java';s=f.read_text()
s=once(s,'"mc7_keep_gpu"}','"mc7_keep_gpu", "mc7_atomic_ssbo"}')
f.write_text(s)
(o/'mc7-atomic-lighting-report.json').write_text(json.dumps({
    'workaround':'native 32-bit atomics through same-byte-range storage buffer; no load/op/store emulation',
    'scope':'ARM Vulkan, compute entry, one direct atomic-only scalar R32 storage texel binding; all variants agree; no competing ABI-changing plan',
    'other shaders':'unchanged','runtime_range':'must be aligned, contiguous and within storage buffer limits',
    'default':'off (experimental)', 'drivers':'system and integrated ID9 path, shared core also exported in W4',
    'validation':'separate software Vulkan concurrent-atomic and SPIR-V CI gate; not hardware tested',
    'limitations':'not a universal all-resource conversion; unsupported shaders remain original; runtime rejection may skip a dispatch when enabled'
},indent=2))
