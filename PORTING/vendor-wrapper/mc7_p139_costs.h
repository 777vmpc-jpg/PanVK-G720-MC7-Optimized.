/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P139 (118.40.207): which materials a scene of FC 27 spends its pixels on.
 *
 * A scene's or replay's picture costs 24 to 50 ms of GPU, 12 to 18 of them in one pass of 105 to 133 draws, and nothing says which draws those are: a Mali has no
 * time for a single draw. It can count the pixels of each one that pass the depth test (an occlusion query). Three pictures a session, at least 8 s apart and 60 pictures into a scene, have
 * every draw of the wide passes counted; half a second later the log gets the total and the ten shaders with most pixels. Then nothing is done any more.
 * Nothing waits for the numbers and nothing drawn changes. MC7_FC_COSTS=0 off. */
#ifndef MC7_P139_COSTS_H
#define MC7_P139_COSTS_H
enum { P139_Q=1024,P139_SHOTS=3,P139_STEADY=60,P139_APART_MS=8000,P139_LATER=30,P139_WIDE=1280 };
struct p139_draw { VkPipeline pipe;uint8_t pass; };
struct p139_sum { uint64_t f,v,px;uint32_t draws;uint8_t pass; };
static struct { VkDevice dev;VkQueryPool pool;PFN_vkResetQueryPool reset;PFN_vkGetQueryPoolResults get;PFN_vkCreateQueryPool create;PFN_vkDestroyQueryPool destroy;
    uint32_t n,missed,steady,shots,wait;uint64_t last;bool dead;struct p139_draw d[P139_Q]; } p139;   /* the recording thread's own, from picture to picture */
static _Atomic(PFN_vkCmdBeginQuery) p139_n_bq;static _Atomic(PFN_vkCmdEndQuery) p139_n_eq;
static _Atomic(PFN_vkCmdDraw) p139_n_draw;static _Atomic(PFN_vkCmdDrawIndexed) p139_n_drawi;
static _Atomic(PFN_vkCmdDrawIndirect) p139_n_drawn;static _Atomic(PFN_vkCmdDrawIndexedIndirect) p139_n_drawin;
static atomic_bool p139_live;
static _Thread_local struct { VkPipeline pipe;bool mine,wide,host;uint8_t pass; } p139_me;   /* mine: this thread counts; host: a query of the host's is open */
/* Sums by shader pair and pass, most pixels first; their number. */
static unsigned p139_rank(const struct p139_draw *d,const uint64_t *px,uint32_t n,void (*names)(VkPipeline,uint64_t *f,uint64_t *v),struct p139_sum *s,unsigned max){
    unsigned k=0;
    for(uint32_t i=0;i<n;i++){
        uint64_t f=0,v=0;unsigned j;names(d[i].pipe,&f,&v);
        for(j=0;j<k&&!(s[j].f==f&&s[j].v==v&&s[j].pass==d[i].pass);j++);
        if(j==k){if(k==max)continue;s[k++]=(struct p139_sum){f,v,0,0,d[i].pass};}
        s[j].px+=px[i];s[j].draws++;
    }
    for(unsigned i=1;i<k;i++)for(unsigned j=i;j&&s[j].px>s[j-1].px;j--){const struct p139_sum t=s[j];s[j]=s[j-1];s[j-1]=t;}
    return k;
}
static void p139_names(VkPipeline p,uint64_t *f,uint64_t *v){const struct mc7_dd_pipe e=mc7_dd_find(p);*f=e.f;*v=e.v;}
static void p139_tell(const uint64_t *px){
    static struct p139_sum s[256];uint64_t all=0;for(uint32_t i=0;i<p139.n;i++)all+=px[i];
    const unsigned k=p139_rank(p139.d,px,p139.n,p139_names,s,256);const double one=1920.0*1080.0;
    LOGI("P139 a scene's picture counted (%u of %u): %u draws, %u not counted, %.2f times 1920x1080 drawn (MC7_FC_COSTS=0 off)",p139.shots,P139_SHOTS,p139.n,p139.missed,(double)all/one);
    for(unsigned i=0;i<k&&i<10&&s[i].px;i++)LOGI("P139   %.3f in pass %u: %u draws, fs %016llx vs %016llx",(double)s[i].px/one,s[i].pass,s[i].draws,(unsigned long long)s[i].f,(unsigned long long)s[i].v);
}
static void p139_free(void){if(p139.pool&&p139.destroy)p139.destroy(p139.dev,p139.pool,NULL);p139.pool=VK_NULL_HANDLE;}
static bool p139_pool(void){
    if(p139.pool)return true;
    if(p139.dead||!p139.dev||!p139.create||!p139.reset||!p139.get)return false;
    const VkQueryPoolCreateInfo c={.sType=VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,.queryType=VK_QUERY_TYPE_OCCLUSION,.queryCount=P139_Q};
    if(p139.create(p139.dev,&c,NULL,&p139.pool)){p139.pool=VK_NULL_HANDLE;p139.dead=true;return false;}
    return true;
}
/* The recording thread, where the finished picture is about to be shown; scene: it is one, or a replay. */
static void p139_picture(bool scene,uint64_t now_ms){
    if(p139.dead||(p139.shots==P139_SHOTS&&!p139.wait&&!p139_me.mine))return;
    if(!p139_me.mine&&atomic_load_explicit(&p139_live,memory_order_relaxed))return;   /* another thread is at it */
    if(p139_me.mine){p139_me.mine=false;atomic_store_explicit(&p139_live,false,memory_order_relaxed);p139.wait=P139_LATER;return;}
    if(p139.wait){
        if(--p139.wait)return;
        static uint64_t px[P139_Q];
        const VkResult r=p139.n?p139.get(p139.dev,p139.pool,0,p139.n,sizeof(uint64_t)*p139.n,px,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT):VK_SUCCESS;
        if(r==VK_NOT_READY){p139.wait=P139_LATER;return;}
        if(r==VK_SUCCESS&&p139.n)p139_tell(px);
        if(r!=VK_SUCCESS)p139.dead=true;
        if(p139.dead||p139.shots==P139_SHOTS)p139_free();
        return;
    }
    p139.steady=scene?p139.steady+1:0;
    if(p139.steady<P139_STEADY||(p139.last&&now_ms-p139.last<P139_APART_MS)||!p139_pool())return;
    p139.reset(p139.dev,p139.pool,0,P139_Q);
    p139.last=now_ms;p139.shots++;p139.steady=p139.n=p139.missed=0;p139_me.pass=0;p139_me.wide=false;p139_me.mine=true;
    atomic_store_explicit(&p139_live,true,memory_order_relaxed);
}
/* A pass begins on this thread. */
static inline void p139_pass(uint32_t width){if(p139_me.mine){p139_me.wide=width>=P139_WIDE;if(p139_me.pass<255)p139_me.pass++;}}
static bool p139_open(VkCommandBuffer cb){
    if(!atomic_load_explicit(&p139_live,memory_order_relaxed)||!p139_me.mine||!p139_me.wide)return false;
    PFN_vkCmdBeginQuery f=atomic_load_explicit(&p139_n_bq,memory_order_relaxed);
    if(!f||p139_me.host||p139.n==P139_Q){p139.missed++;return false;}
    p139.d[p139.n]=(struct p139_draw){p139_me.pipe,p139_me.pass};
    f(cb,p139.pool,p139.n,VK_QUERY_CONTROL_PRECISE_BIT);return true;
}
static void p139_shut(VkCommandBuffer cb){atomic_load_explicit(&p139_n_eq,memory_order_relaxed)(cb,p139.pool,p139.n++);}
static VKAPI_ATTR void VKAPI_CALL p139_begin_query(VkCommandBuffer cb,VkQueryPool p,uint32_t q,VkQueryControlFlags c){p139_me.host=true;atomic_load_explicit(&p139_n_bq,memory_order_relaxed)(cb,p,q,c);}
static VKAPI_ATTR void VKAPI_CALL p139_end_query(VkCommandBuffer cb,VkQueryPool p,uint32_t q){p139_me.host=false;atomic_load_explicit(&p139_n_eq,memory_order_relaxed)(cb,p,q);}
#define P139_AROUND(next,...) do{const bool o=p139_open(cb);atomic_load_explicit(&next,memory_order_relaxed)(__VA_ARGS__);if(o)p139_shut(cb);}while(0)
static VKAPI_ATTR void VKAPI_CALL p139_draw(VkCommandBuffer cb,uint32_t vc,uint32_t ic,uint32_t fv,uint32_t fi){P139_AROUND(p139_n_draw,cb,vc,ic,fv,fi);}
static VKAPI_ATTR void VKAPI_CALL p139_drawi(VkCommandBuffer cb,uint32_t xc,uint32_t ic,uint32_t fx,int32_t vo,uint32_t fi){P139_AROUND(p139_n_drawi,cb,xc,ic,fx,vo,fi);}
static VKAPI_ATTR void VKAPI_CALL p139_drawn(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o_,uint32_t dc,uint32_t s){P139_AROUND(p139_n_drawn,cb,b,o_,dc,s);}
static VKAPI_ATTR void VKAPI_CALL p139_drawin(VkCommandBuffer cb,VkBuffer b,VkDeviceSize o_,uint32_t dc,uint32_t s){P139_AROUND(p139_n_drawin,cb,b,o_,dc,s);}
static bool p139_on(void){static atomic_int on=-1;int o=atomic_load_explicit(&on,memory_order_relaxed);if(o<0){const char *e=getenv("MC7_FC_COSTS");o=!(e&&!strcmp(e,"0"))&&p1_title("/0100C49025D3E000");if(getenv("DM_TEMP"))atomic_store(&on,o);}return o>0;}
/* Next to the driver. */
static PFN_vkVoidFunction p139_wrap(VkDevice dev,PFN_vkGetDeviceProcAddr g,const char *name,PFN_vkVoidFunction real){
    if(!real||!name||!p139_on())return real;
#define P139_W(N,P,F) if(!strcmp(name,#N)){PFN_##N none=NULL,t=(PFN_##N)real;return atomic_compare_exchange_strong(&P,&none,t)||none==t?(PFN_vkVoidFunction)F:real;}
    P139_W(vkCmdDraw,p139_n_draw,p139_draw)
    P139_W(vkCmdDrawIndexed,p139_n_drawi,p139_drawi)
    P139_W(vkCmdDrawIndirect,p139_n_drawn,p139_drawn)
    P139_W(vkCmdDrawIndexedIndirect,p139_n_drawin,p139_drawin)
    P139_W(vkCmdEndQuery,p139_n_eq,p139_end_query)
    if(!strcmp(name,"vkCmdBeginQuery")){
        PFN_vkCmdBeginQuery none=NULL,t=(PFN_vkCmdBeginQuery)real;
        if(!atomic_compare_exchange_strong(&p139_n_bq,&none,t)&&none!=t)return real;
        if(!p139.dev){p139.create=(PFN_vkCreateQueryPool)g(dev,"vkCreateQueryPool");p139.reset=(PFN_vkResetQueryPool)g(dev,"vkResetQueryPool");p139.get=(PFN_vkGetQueryPoolResults)g(dev,"vkGetQueryPoolResults");p139.destroy=(PFN_vkDestroyQueryPool)g(dev,"vkDestroyQueryPool");p139.dev=dev;}
        else if(p139.dev!=dev)p139.dead=true;   /* a second device: none of the first one's pool */
        return (PFN_vkVoidFunction)p139_begin_query;
    }
#undef P139_W
    return real;
}
#endif
