/* P41 (118.40.53): narrow 8/16-bit integer render targets on Mali. The Arm
 * driver saturates an integer fragment output wider than its target where the
 * console keeps the low bits (and sign-extends SINT); MaliPeanutGPT's host
 * fixes that in the SPIR-V of the pixel shader (vka_spv_fout_narrow, M4B,
 * MIT-compatible host code by its author), measured on a Mali-G925: 8 of 8 out of
 * range cases saturated before, none after. Here the same rewrite is done
 * for every game, at pipeline creation, where the colour formats are known.
 * Opt-in: MC7_NARROW_RT=1 (not measured on the G720). Fragment modules are
 * kept (copied) while it is on. */
#include <stdlib.h>
#include <string.h>
typedef struct { uint32_t *w; size_t n, cap; } mc7_nr_vec;
static int mc7_nr_put(mc7_nr_vec *v,uint32_t x){
    if(v->n==v->cap){size_t c=v->cap?2*v->cap:4096;uint32_t *p=realloc(v->w,c*4);if(!p)return 0;v->w=p;v->cap=c;}
    v->w[v->n++]=x;return 1;
}
static int mc7_nr_put_n(mc7_nr_vec *v,const uint32_t *x,size_t n){for(size_t i=0;i<n;i++)if(!mc7_nr_put(v,x[i]))return 0;return 1;}
enum { MC7_NR_OpTypeInt=21, MC7_NR_OpTypeVector=23, MC7_NR_OpTypePointer=32, MC7_NR_OpFunction=54, MC7_NR_OpVariable=59, MC7_NR_OpStore=62,
       MC7_NR_OpAccessChain=65, MC7_NR_OpInBoundsAccessChain=66, MC7_NR_OpDecorate=71, MC7_NR_OpConstant=43, MC7_NR_OpConstantComposite=44,
       MC7_NR_OpShiftRightArithmetic=195, MC7_NR_OpShiftLeftLogical=196, MC7_NR_OpBitwiseAnd=199, MC7_NR_DecLocation=30, MC7_NR_SCOutput=3 };
static uint32_t *mc7_nr_patch(const uint32_t *w, size_t nw, uint32_t narrow_mask, size_t *out_nw, char *err, size_t errn) {
#define FAIL(...) do { if (err && errn) snprintf(err, errn, __VA_ARGS__); goto fail; } while (0)
    if (!narrow_mask || nw < 5 || w[0] != 0x07230203) return NULL;
    uint32_t bound = w[3], *loc = calloc(bound, 4), *ty = calloc(bound, 4), *ptee = calloc(bound, 4);
    uint8_t *vmode = calloc(bound, 1), *vcomp = calloc(bound, 1);
    mc7_nr_vec o = {0};
    if (!loc || !ty || !ptee || !vmode || !vcomp) FAIL("out of memory");
    for (uint32_t i = 0; i < bound; i++) loc[i] = ~0u;
    uint32_t t_int[2] = {0}, t_ivec[2][5] = {{0}};
    size_t first_fn = nw;
    for (size_t i = 5; i < nw;) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16;
        if (!len || i + len > nw) FAIL("bad instruction at word %zu", i);
        if (op == MC7_NR_OpDecorate && len >= 4 && w[i + 2] == MC7_NR_DecLocation && w[i + 1] < bound) loc[w[i + 1]] = w[i + 3];
        else if (op == MC7_NR_OpTypeInt && len >= 4 && w[i + 2] == 32 && w[i + 1] < bound) { int c = w[i + 3] ? 1 : 0; t_int[c] = w[i + 1]; ty[w[i + 1]] = (uint32_t)((c + 1) << 4 | 1); }
        else if (op == MC7_NR_OpTypeVector && len >= 4 && w[i + 3] >= 2 && w[i + 3] <= 4 && w[i + 1] < bound) {
            for (int c = 0; c < 2; c++) if (w[i + 2] == t_int[c] && t_int[c]) { t_ivec[c][w[i + 3]] = w[i + 1]; ty[w[i + 1]] = (uint32_t)((c + 1) << 4 | w[i + 3]); }
        }
        else if (op == MC7_NR_OpTypePointer && len >= 4 && w[i + 2] == MC7_NR_SCOutput && w[i + 1] < bound) ptee[w[i + 1]] = w[i + 3];
        else if (op == MC7_NR_OpFunction && first_fn == nw) first_fn = i;
        i += len;
    }
    for (int c = 0; c < 2; c++) t_ivec[c][1] = t_int[c];
    int any = 0; uint32_t need_vec[2] = {0}, need_val[5] = {0};
    for (size_t i = 5; i < first_fn;) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16;
        if (op == MC7_NR_OpVariable && len >= 4 && w[i + 3] == MC7_NR_SCOutput && w[i + 1] < bound && w[i + 2] < bound) {
            uint32_t id = w[i + 2], l = loc[id], pt = ptee[w[i + 1]], inf = pt < bound ? ty[pt] : 0;
            uint32_t mode = l < 8 ? ((narrow_mask >> (3 * l)) & 7u) : 0;
            if (mode >= 1 && mode <= 4 && inf) {
                int c = (inf >> 4) - 1, n = (int)(inf & 15);
                if ((mode <= 2 && c == 0) || (mode >= 3 && c == 1)) {
                    vmode[id] = (uint8_t)(mode | 16); vcomp[id] = (uint8_t)n; any = 1;
                    need_val[mode] |= 1u << n; need_vec[c] |= 1u << n;
                }
            }
        }
        i += len;
    }
    if (!any) { free(loc); free(ty); free(ptee); free(vmode); free(vcomp); return NULL; }
    static const uint32_t mvals[5] = {0, 0xffu, 0xffffu, 24u, 16u};
    uint32_t nb = bound, cid[5] = {0}, vid[5][5] = {{0}};
    for (int m = 1; m <= 4; m++) if (need_val[m]) {
        int c = m >= 3 ? 1 : 0;
        if (!t_int[c]) FAIL("missing int32 type");
        cid[m] = nb++;
        for (int n = 2; n <= 4; n++) if (need_val[m] >> n & 1) { if (!t_ivec[c][n]) FAIL("missing ivec type"); vid[m][n] = nb++; }
        vid[m][1] = cid[m];
    }
    if (!mc7_nr_put_n(&o, w, 5)) FAIL("out of memory");
    for (size_t i = 5; i < nw;) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16; const uint32_t *in = w + i;
        if (i == first_fn) {
            for (int m = 1; m <= 4; m++) if (cid[m]) {
                int c = m >= 3 ? 1 : 0;
                uint32_t x[4] = {4u << 16 | MC7_NR_OpConstant, t_int[c], cid[m], mvals[m]}; if (!mc7_nr_put_n(&o, x, 4)) FAIL("out of memory");
                for (int n = 2; n <= 4; n++) if (vid[m][n]) {
                    uint32_t cc[7] = {(uint32_t)(3 + n) << 16 | MC7_NR_OpConstantComposite, t_ivec[c][n], vid[m][n], cid[m], cid[m], cid[m], cid[m]};
                    if (!mc7_nr_put_n(&o, cc, (size_t)(3 + n))) FAIL("out of memory");
                }
            }
        }
        if ((op == MC7_NR_OpAccessChain || op == MC7_NR_OpInBoundsAccessChain) && len >= 4 && w[i + 3] < bound && (vmode[w[i + 3]] & 16)) {
            uint32_t r = w[i + 2];
            if (r < bound) { vmode[r] = vmode[w[i + 3]] & 7; vcomp[r] = 1; need_val[vmode[r]] |= 2u; }
        }
        if (op == MC7_NR_OpStore && len >= 3 && w[i + 1] < bound && (vmode[w[i + 1]] & 7)) {
            uint32_t ptr = w[i + 1], mode = vmode[ptr] & 7, n = vcomp[ptr] ? vcomp[ptr] : 1;
            int c = mode >= 3 ? 1 : 0; uint32_t vt = t_ivec[c][n], kc = vid[mode][n];
            if (vt && kc) {
                if (mode <= 2) {
                    uint32_t t1 = nb++;
                    uint32_t and_op[5] = {5u << 16 | MC7_NR_OpBitwiseAnd, vt, t1, w[i + 2], kc};
                    if (!mc7_nr_put_n(&o, and_op, 5) || !mc7_nr_put_n(&o, in, len)) FAIL("out of memory");
                    o.w[o.n - len + 2] = t1;
                } else {
                    uint32_t t1 = nb++, t2 = nb++;
                    uint32_t shl[5] = {5u << 16 | MC7_NR_OpShiftLeftLogical, vt, t1, w[i + 2], kc};
                    uint32_t sar[5] = {5u << 16 | MC7_NR_OpShiftRightArithmetic, vt, t2, t1, kc};
                    if (!mc7_nr_put_n(&o, shl, 5) || !mc7_nr_put_n(&o, sar, 5) || !mc7_nr_put_n(&o, in, len)) FAIL("out of memory");
                    o.w[o.n - len + 2] = t2;
                }
                i += len; continue;
            }
        }
        if (!mc7_nr_put_n(&o, in, len)) FAIL("out of memory");
        i += len;
    }
    o.w[3] = nb;
    free(loc); free(ty); free(ptee); free(vmode); free(vcomp);
    *out_nw = o.n; return o.w;
fail:
    free(loc); free(ty); free(ptee); free(vmode); free(vcomp); free(o.w);
    return NULL;
#undef FAIL
}

struct mc7_nr_entry {
    VkShaderModule m;
    size_t bytes;
    struct mc7_nr_entry *next;
    atomic_uint refs;
    uint32_t w[];
};
static struct mc7_nr_entry *mc7_nr_map[256];
static pthread_mutex_t mc7_nr_mu=PTHREAD_MUTEX_INITIALIZER;
static size_t mc7_nr_total;
static atomic_int mc7_nr_state=-1;
static int mc7_nr_on(void){
    int s=atomic_load(&mc7_nr_state);
    if(s>=0)return s;
    const char *e=getenv("MC7_NARROW_RT");
    if(!e&&!getenv("DM_TEMP"))return 0;
    s=e?strcmp(e,"0")!=0:(nx_compat_mode()&&p1_title("/0100C49025D3E000"));
    atomic_store(&mc7_nr_state,s);
    if(s)LOGI("P41 narrow integer RT wrapping: on (MC7_NARROW_RT=0/1; classic RP + dynamic)");
    return s;
}
/* P78 is independent of P41's integer conversion, especially on TW3.
 * Never decide from the launcher's title-less readiness device. */
enum { MC7_HDR_OFF, MC7_HDR_FC, MC7_HDR_TW };
static atomic_int mc7_hdr_state=-1;
static int mc7_hdr_profile(void){
    int v=atomic_load(&mc7_hdr_state);
    if(v>=0)return v;
    const char *build=getenv("DM_BUILD_COMMIT"),*pack=getenv("PN_BUILD_ID");
    if(!nx_compat_mode()||!build||!*build||!getenv("DM_TEMP"))return 0;
    if((!pack||!*pack)&&(p1_title("/01003D100E9C6000")||
        (p1_title("/0100C49025D3E000")&&!atomic_load(&mc7_fc27_verified_pack))))return 0;
    const char *opt=getenv("MC7_HDR_FIX");
    v=opt&&!strcmp(opt,"0")?0:mc7_fc27_docked_655360(build,pack,getenv("DM_OPMODE"))?MC7_HDR_FC:
        p72_witcher_host(build,pack)?MC7_HDR_TW:0;
    int uninitialized=-1;
    if(atomic_compare_exchange_strong(&mc7_hdr_state,&uninitialized,v)&&v)
        LOGI("P78 HDR profile=%s (MC7_HDR_FIX=0 disables)",v==MC7_HDR_FC?"FC27":"Witcher3");
    return atomic_load(&mc7_hdr_state);
}
static unsigned mc7_nr_key(VkShaderModule m){return (unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&255u);}
static void mc7_nr_remember(VkShaderModule m,const uint32_t *w,size_t bytes){
    if((!mc7_nr_on()&&!mc7_hdr_profile())||!w||bytes<20||bytes%4||mc7_spv_stage(w,bytes/4)!=4)return;
    const size_t limit=(mc7_hdr_profile()==MC7_HDR_TW?16u:96u)<<20;
    if(bytes>limit)return;
    struct mc7_nr_entry *e=malloc(sizeof(*e)+bytes);
    if(!e)return;
    e->m=m;e->bytes=bytes;atomic_init(&e->refs,1);
    unsigned k=mc7_nr_key(m);
    pthread_mutex_lock(&mc7_nr_mu);
    if(mc7_nr_total>limit-bytes){pthread_mutex_unlock(&mc7_nr_mu);free(e);return;}
    memcpy(e->w,w,bytes);
    e->next=mc7_nr_map[k];mc7_nr_map[k]=e;mc7_nr_total+=bytes;
    pthread_mutex_unlock(&mc7_nr_mu);
}
/* One immutable copy per live fragment module. Multiple pipeline workers
 * can read it without copying the entire SPIR-V under the map lock. */
static void mc7_nr_release(struct mc7_nr_entry *e){
    if(e&&atomic_fetch_sub_explicit(&e->refs,1,memory_order_acq_rel)==1)free(e);
}
static void mc7_nr_forget(VkShaderModule m){
    if(atomic_load(&mc7_nr_state)<=0&&atomic_load(&mc7_hdr_state)<=0)return;
    pthread_mutex_lock(&mc7_nr_mu);
    struct mc7_nr_entry **p=&mc7_nr_map[mc7_nr_key(m)];while(*p&&(*p)->m!=m)p=&(*p)->next;
    struct mc7_nr_entry *e=*p;
    if(e){*p=e->next;mc7_nr_total-=e->bytes;}
    pthread_mutex_unlock(&mc7_nr_mu);
    mc7_nr_release(e);
}
static struct mc7_nr_entry *mc7_nr_acquire(VkShaderModule m){
    pthread_mutex_lock(&mc7_nr_mu);
    struct mc7_nr_entry *e=mc7_nr_map[mc7_nr_key(m)];
    while(e&&e->m!=m)e=e->next;
    if(e)atomic_fetch_add_explicit(&e->refs,1,memory_order_relaxed);
    pthread_mutex_unlock(&mc7_nr_mu);
    return e;
}
/* Mode per colour location, 3 bits each: 1 UINT8, 2 UINT16, 3 SINT8, 4 SINT16. */
static uint32_t mc7_nr_mask(const VkFormat *f,uint32_t n){
    uint32_t mask=0;
    for(uint32_t i=0;i<n&&i<8;i++){
        uint32_t m=0;
        switch(f[i]){
        case VK_FORMAT_R8_UINT:case VK_FORMAT_R8G8_UINT:case VK_FORMAT_R8G8B8_UINT:case VK_FORMAT_R8G8B8A8_UINT:m=1;break;
        case VK_FORMAT_R16_UINT:case VK_FORMAT_R16G16_UINT:case VK_FORMAT_R16G16B16_UINT:case VK_FORMAT_R16G16B16A16_UINT:m=2;break;
        case VK_FORMAT_R8_SINT:case VK_FORMAT_R8G8_SINT:case VK_FORMAT_R8G8B8_SINT:case VK_FORMAT_R8G8B8A8_SINT:m=3;break;
        case VK_FORMAT_R16_SINT:case VK_FORMAT_R16G16_SINT:case VK_FORMAT_R16G16B16_SINT:case VK_FORMAT_R16G16B16A16_SINT:m=4;break;
        default:break;}
        mask|=m<<(3*i);
    }
    return mask;
}
static unsigned mc7_hdr_width(VkFormat f){
    switch(f){
    case VK_FORMAT_R16_SFLOAT:case VK_FORMAT_R16G16_SFLOAT:
    case VK_FORMAT_R16G16B16_SFLOAT:case VK_FORMAT_R16G16B16A16_SFLOAT:return 16;
    case VK_FORMAT_R32_SFLOAT:case VK_FORMAT_R32G32_SFLOAT:
    case VK_FORMAT_R32G32B32_SFLOAT:case VK_FORMAT_R32G32B32A32_SFLOAT:return 32;
    case VK_FORMAT_B10G11R11_UFLOAT_PACK32:return 11;
    default:return 0;
    }
}
/* P69 (118.40.123): 1 when every colour target is 8-bit UNORM / sRGB, at
 * least one (the frame FC 27's menus are drawn into: mc7_fc_bg_fill.h). */
static int mc7_nr_u8(const VkFormat *f,uint32_t n){
    int got=0;
    for(uint32_t i=0;i<n&&i<8;i++){
        switch(f[i]){
        case VK_FORMAT_UNDEFINED:break;
        case VK_FORMAT_R8G8B8A8_UNORM:case VK_FORMAT_R8G8B8A8_SRGB:case VK_FORMAT_B8G8R8A8_UNORM:case VK_FORMAT_B8G8R8A8_SRGB:
        case VK_FORMAT_A8B8G8R8_UNORM_PACK32:case VK_FORMAT_A8B8G8R8_SRGB_PACK32:got=1;break;
        default:return 0;
        }
    }
    return got;
}
static int mc7_bg69_on(void);   /* mc7_fc_bg_fill.h */
/* Keep all pipeline selection data in one lookup. A compatibility pass
 * describes formats only: it cannot prove the presence of history texels. */
struct mc7_nr_target {
    uint32_t mask;
    struct mc7_dd_formats formats;
    bool u8;
};
static struct mc7_nr_target mc7_nr_classify(const VkFormat *f,uint32_t n,VkFormat depth){
    struct mc7_nr_target t={0};
    if(!f||!n)return t;
    if(mc7_nr_on())t.mask=mc7_nr_mask(f,n);
    t.formats=(struct mc7_dd_formats){f[0],depth,n};
    t.u8=mc7_bg69_on()>0&&mc7_nr_u8(f,n);
    return t;
}
static unsigned mc7_hdr_channels(VkFormat f){
    switch(f){
    case VK_FORMAT_R16_SFLOAT:case VK_FORMAT_R32_SFLOAT:return 1;
    case VK_FORMAT_R16G16_SFLOAT:case VK_FORMAT_R32G32_SFLOAT:return 2;
    case VK_FORMAT_R16G16B16_SFLOAT:case VK_FORMAT_R32G32B32_SFLOAT:case VK_FORMAT_B10G11R11_UFLOAT_PACK32:return 3;
    default:return 4;
    }
}
enum mc7_hdr_action { MC7_HDR_SKIP, MC7_HDR_HOLD, MC7_HDR_GUARD };
static enum mc7_hdr_action mc7_hdr_choose(const struct mc7_nr_target *t,int profile,bool hold,
                                         const VkPipelineColorBlendStateCreateInfo *blend){
    /* Discard affects all attachments, depth and stencil. Never use it for
     * mixed targets, compositing, partially masked or depth-writing passes. */
    if(t->mask||t->formats.color_count!=1||!blend||blend->logicOpEnable||
       blend->attachmentCount!=1||!blend->pAttachments||blend->pAttachments[0].blendEnable)return MC7_HDR_SKIP;
    VkFormat f=t->formats.color;
    unsigned bits=mc7_hdr_width(f);
    if(!bits)return MC7_HDR_SKIP;
    const VkColorComponentFlags writes=blend->pAttachments[0].colorWriteMask;
    if(!writes)return MC7_HDR_SKIP;
    if(profile==MC7_HDR_TW){
        if(bits==11&&t->formats.depth==VK_FORMAT_D24_UNORM_S8_UINT)return MC7_HDR_GUARD;
        return MC7_HDR_SKIP;
    }
    if(!hold||t->formats.depth!=VK_FORMAT_UNDEFINED)return MC7_HDR_SKIP;
    /* The FC data passes are unblended, depthless, single-attachment
     * writes. Never discard from the ordinary packed-HDR scene pass. */
    if(bits==32||(profile==MC7_HDR_FC&&bits==16)){
        unsigned mask=(1u<<mc7_hdr_channels(f))-1u;
        if((writes&mask)!=mask)return MC7_HDR_SKIP;
        return MC7_HDR_HOLD;
    }
    return MC7_HDR_SKIP;
}
struct mc7_nr_rp {
    VkRenderPass rp;
    uint32_t nsub;
    struct mc7_nr_target target[8];
    struct mc7_nr_rp *next;
};
static atomic_int mc7_nr_rp_used;
static struct mc7_nr_rp *mc7_nr_rpmap[128];
static unsigned mc7_nr_rpkey(VkRenderPass rp){return (unsigned)(((uintptr_t)rp^((uintptr_t)rp>>9))&127u);}
static void mc7_nr_rp_put(VkRenderPass rp,uint32_t nsub,const struct mc7_nr_target *targets){
    if(!rp||!nsub||nsub>8)return;
    struct mc7_nr_rp *e=calloc(1,sizeof(*e));if(!e)return;
    e->rp=rp;e->nsub=nsub;memcpy(e->target,targets,nsub*sizeof(*targets));
    unsigned k=mc7_nr_rpkey(rp);
    pthread_mutex_lock(&mc7_nr_mu);
    e->next=mc7_nr_rpmap[k];mc7_nr_rpmap[k]=e;
    pthread_mutex_unlock(&mc7_nr_mu);
    atomic_store(&mc7_nr_rp_used,1);
}
static void mc7_nr_rp_del(VkRenderPass rp){
    if(!rp||!atomic_load(&mc7_nr_rp_used))return;
    unsigned k=mc7_nr_rpkey(rp);
    pthread_mutex_lock(&mc7_nr_mu);
    struct mc7_nr_rp **p=&mc7_nr_rpmap[k];
    while(*p&&(*p)->rp!=rp)p=&(*p)->next;
    if(*p){struct mc7_nr_rp *e=*p;*p=e->next;free(e);}
    pthread_mutex_unlock(&mc7_nr_mu);
}
static struct mc7_nr_target mc7_nr_get(VkRenderPass rp,uint32_t subpass){
    struct mc7_nr_target t={0};
    if(!rp||subpass>=8||!atomic_load(&mc7_nr_rp_used))return t;
    pthread_mutex_lock(&mc7_nr_mu);
    for(struct mc7_nr_rp *e=mc7_nr_rpmap[mc7_nr_rpkey(rp)];e;e=e->next)
        if(e->rp==rp){if(subpass<e->nsub)t=e->target[subpass];break;}
    pthread_mutex_unlock(&mc7_nr_mu);
    return t;
}
static struct mc7_dd_formats mc7_nr_rp_formats(VkRenderPass rp,uint32_t subpass){
    return mc7_nr_get(rp,subpass).formats;
}
static struct mc7_nr_target mc7_nr_pipeline(const VkGraphicsPipelineCreateInfo *ci){
    if(ci->renderPass)return mc7_nr_get(ci->renderPass,ci->subpass);
    for(const VkBaseInStructure *b=ci->pNext;b;b=b->pNext)
        if(b->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO){
            const VkPipelineRenderingCreateInfo *r=(const VkPipelineRenderingCreateInfo *)b;
            return mc7_nr_classify(r->pColorAttachmentFormats,r->colorAttachmentCount,
                r->depthAttachmentFormat?r->depthAttachmentFormat:r->stencilAttachmentFormat);
        }
    return (struct mc7_nr_target){0};
}
static void mc7_nr_note_rp1(VkRenderPass rp,const VkRenderPassCreateInfo *ci){
    if(!rp||!ci||!ci->attachmentCount||!ci->pAttachments||!ci->subpassCount||!ci->pSubpasses)return;
    const int nr=mc7_nr_on(),fill=mc7_bg69_on()>0,diag=mc7_dd_init()>0;
    if(!nr&&!fill&&!diag&&!mc7_hdr_profile())return;
    uint32_t nsub=ci->subpassCount<8?ci->subpassCount:8;
    struct mc7_nr_target targets[8]={0};
    for(uint32_t s=0;s<nsub;s++){
        const VkSubpassDescription *sp=&ci->pSubpasses[s];
        VkFormat fmts[8];uint32_t nc=sp->colorAttachmentCount<8?sp->colorAttachmentCount:8;
        for(uint32_t i=0;i<nc;i++){
            uint32_t att=sp->pColorAttachments?sp->pColorAttachments[i].attachment:VK_ATTACHMENT_UNUSED;
            fmts[i]=(att<ci->attachmentCount)?ci->pAttachments[att].format:VK_FORMAT_UNDEFINED;
        }
        const uint32_t depth=sp->pDepthStencilAttachment?sp->pDepthStencilAttachment->attachment:VK_ATTACHMENT_UNUSED;
        targets[s]=mc7_nr_classify(fmts,nc,depth<ci->attachmentCount?ci->pAttachments[depth].format:VK_FORMAT_UNDEFINED);
    }
    mc7_nr_rp_put(rp,nsub,targets);
}
static void mc7_nr_note_rp2(VkRenderPass rp,const VkRenderPassCreateInfo2 *ci){
    if(!rp||!ci||!ci->attachmentCount||!ci->pAttachments||!ci->subpassCount||!ci->pSubpasses)return;
    const int nr=mc7_nr_on(),fill=mc7_bg69_on()>0,diag=mc7_dd_init()>0;
    if(!nr&&!fill&&!diag&&!mc7_hdr_profile())return;
    uint32_t nsub=ci->subpassCount<8?ci->subpassCount:8;
    struct mc7_nr_target targets[8]={0};
    for(uint32_t s=0;s<nsub;s++){
        const VkSubpassDescription2 *sp=&ci->pSubpasses[s];
        VkFormat fmts[8];uint32_t nc=sp->colorAttachmentCount<8?sp->colorAttachmentCount:8;
        for(uint32_t i=0;i<nc;i++){
            uint32_t att=sp->pColorAttachments?sp->pColorAttachments[i].attachment:VK_ATTACHMENT_UNUSED;
            fmts[i]=(att<ci->attachmentCount)?ci->pAttachments[att].format:VK_FORMAT_UNDEFINED;
        }
        const uint32_t depth=sp->pDepthStencilAttachment?sp->pDepthStencilAttachment->attachment:VK_ATTACHMENT_UNUSED;
        targets[s]=mc7_nr_classify(fmts,nc,depth<ci->attachmentCount?ci->pAttachments[depth].format:VK_FORMAT_UNDEFINED);
    }
    mc7_nr_rp_put(rp,nsub,targets);
}
