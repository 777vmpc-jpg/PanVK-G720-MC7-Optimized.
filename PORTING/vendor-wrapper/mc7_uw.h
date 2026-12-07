/* SPDX-License-Identifier: GPL-3.0-or-later
 * P42 ultrawide (118.40.78: a test copy; 118.40.79: in the one build, on by
 * default for EA SPORTS FC 27 and DRAGON BALL Sparking! ZERO, MC7_UW=0/1 for
 * any title). The game draws its 16:9 view; here the 3D view is squeezed
 * across so a wider field fits in the same picture, and the host's "Stretch
 * to screen" widens it back: the full screen, the right shapes.
 *
 *  - 3D: a vertex shader whose gl_Position.w is computed (a projection: w is
 *    not a constant or a copied vertex attribute), with or without vertex
 *    attributes (FC 27 draws its player marker and some HUD pieces by
 *    pulling vertices from buffers), gets, before each return of its entry
 *    point, gl_Position.x *= k, k a specialization constant (SpecId 19779)
 *    that is 1.0 unless a pipeline sets it; k = (16 / 9) / screen aspect.
 *  - 2D (FC 27; MC7_UW_UI=0/1): a vertex shader with vertex attributes and
 *    a constant w (HUD, menus, the title screen, markers, and also
 *    full-screen passes) gets the same.
 *  - Edges: a vertex on or past a left or right edge (x * x >= 0.998 w * w)
 *    stays where it is, so a full-screen quad still covers the screen; a 3D
 *    shader keeps that only for w = 1 (an orthographic layer: FC 27's intro
 *    movie and menu backgrounds, Unreal's Slate UI), never for a projected
 *    vertex. 118.40.79 squeezed those layers whole: bars at the sides.
 *  - Twins (118.40.80): every such pipeline is made as asked and once more
 *    with k; the one with k is bound only while the viewport (else the
 *    render area) is screen-shaped: 16:9 within 3 %, at least 320x180.
 *    Shadow maps, reflections, cube maps, glyph caches and atlases are drawn
 *    as asked; a depth prepass on the screen is squeezed like the colour
 *    passes that test against it.
 *  - The screen aspect is the swapchain's (MC7_UW_ASPECT=w:h sets it).
 * What the game computes from its own 16:9 camera does not follow: objects
 * past the old edges are culled by the game, and effects that rebuild
 * positions from depth (shadows on the ground, reflections, TAA history)
 * are off toward the sides. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

enum { MC7_UW_SPEC=19779, MC7_UW_MODS=32768, MC7_UW_PAIRS=16384 };
#ifndef MC7_UW_BUILD
#define MC7_UW_BUILD 0
#endif
static int mc7_uw_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_UW");
    if(!e&&!getenv("DM_TEMP")&&!getenv("DM_BUILD_COMMIT"))return 0;
    v=e?strcmp(e,"0")!=0:(MC7_UW_BUILD||p1_title("/0100C49025D3E000")||p1_title("/010035F022078000"));
    atomic_store(&on,v);
    LOGI("P42 ultrawide (3D view squeezed for Stretch to screen): %s (MC7_UW=0/1; on by default for FC 27 and Sparking! ZERO)",v?"on":"off");
    return v;
}
/* the 2D layers too (see above): FC 27 by default */
static int mc7_uw_ui_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(mc7_uw_on()<=0)return 0;
    const char *e=getenv("MC7_UW_UI");
    v=e?strcmp(e,"0")!=0:p1_title("/0100C49025D3E000");
    atomic_store(&on,v);
    LOGI("P42 ultrawide 2D layers (HUD, menus, markers) squeezed on screen-shaped targets: %s (MC7_UW_UI=0/1)",v?"on":"off");
    return v;
}
static _Atomic uint32_t mc7_uw_aspect_bits;   /* float bits of the screen's long / short side */
/* The first k is kept for the process: every twin, made before or after
 * the swapchain, squeezes the same (passes that test depth for equality
 * draw the same pixels). */
static _Atomic uint32_t mc7_uw_k_bits;
static float mc7_uw_k_calc(void);
static float mc7_uw_k(void){
    uint32_t b=atomic_load_explicit(&mc7_uw_k_bits,memory_order_relaxed);
    if(!b){float k=mc7_uw_k_calc();memcpy(&b,&k,4);uint32_t z=0;
        if(!atomic_compare_exchange_strong(&mc7_uw_k_bits,&z,b))b=z;}
    float k;memcpy(&k,&b,4);return k;
}
static float mc7_uw_k_calc(void){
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
/* What a stored position component is made of. CALC: anything computed or
 * read from memory (a projection); the others leave a 2D position. */
enum { MC7_UW_K_CONST=1, MC7_UW_K_INPUT=2, MC7_UW_K_KEPT=3, MC7_UW_K_CALC=4 };
typedef struct {
    const uint32_t *w; uint32_t bound;
    const uint32_t *def;   /* word offset of the instruction that makes the id (traced ops only) */
    const uint32_t *ty;    /* its result type (constants and traced ops) */
    const uint8_t *vsz;    /* components of a scalar (1) or vector type */
    const uint8_t *cst;    /* a constant */
    const uint8_t *sc;     /* storage class + 1 of a variable */
    const uint8_t *pc;     /* a Position pointer: component + 1, or 5 for the vector */
} mc7_uw_ctx;
static unsigned mc7_uw_size(const mc7_uw_ctx *c,uint32_t id){
    if(id>=c->bound)return 0;
    uint32_t t=c->ty[id];return t&&t<c->bound?c->vsz[t]:0;
}
/* the constituent of CompositeConstruct cc (len words) holding component t, or 0 */
static uint32_t mc7_uw_part(const mc7_uw_ctx *c,const uint32_t *cc,uint32_t len,uint32_t t){
    if(len<4)return 0;
    unsigned m=len-3,total=mc7_uw_size(c,cc[2]);
    if(total&&t<total){                                                       /* from the end */
        unsigned pos=total;
        for(unsigned j=m;j-->0;){unsigned sz=mc7_uw_size(c,cc[3+j]);if(!sz||sz>pos)break;pos-=sz;if(t>=pos)return cc[3+j];}
    }
    unsigned pos=0;                                                           /* from the start */
    for(unsigned j=0;j<m;j++){unsigned sz=mc7_uw_size(c,cc[3+j]);if(!sz)return 0;if(t<pos+sz)return cc[3+j];pos+=sz;}
    return 0;
}
static int mc7_uw_kind(const mc7_uw_ctx *c,uint32_t v){
    for(int d=0;d<32;d++){
        if(v>=c->bound)return MC7_UW_K_CALC;
        if(c->cst[v])return MC7_UW_K_CONST;
        uint32_t at=c->def[v];if(!at)return MC7_UW_K_CALC;
        const uint32_t *in=c->w+at;uint32_t op=in[0]&0xffffu,len=in[0]>>16;
        if(op==81&&len>=4){                                                   /* CompositeExtract */
            uint32_t s=in[3];
            if(len==5&&s<c->bound&&c->def[s]){const uint32_t *cc=c->w+c->def[s];
                if((cc[0]&0xffffu)==80){uint32_t part=mc7_uw_part(c,cc,cc[0]>>16,in[4]);if(!part)return MC7_UW_K_CALC;v=part;continue;}}   /* of a CompositeConstruct */
            v=s;continue;
        }
        if(op==124&&len>=4){v=in[3];continue;}                                /* Bitcast */
        if(op==61&&len>=4){                                                   /* Load */
            uint32_t p=in[3];
            if(p<c->bound&&c->sc[p]==2)return MC7_UW_K_INPUT;
            if(p<c->bound&&c->def[p]){const uint32_t *ac=c->w+c->def[p];uint32_t aop=ac[0]&0xffffu;
                if((aop==65||aop==66)&&(ac[0]>>16)>=4&&ac[3]<c->bound&&c->sc[ac[3]]==2)return MC7_UW_K_INPUT;}
            return MC7_UW_K_CALC;
        }
        return MC7_UW_K_CALC;
    }
    return MC7_UW_K_CALC;
}
static int mc7_uw_vec_kind(const mc7_uw_ctx *c,uint32_t v,unsigned comp){
    for(int d=0;d<64;d++){
        if(v>=c->bound)return MC7_UW_K_CALC;
        if(c->cst[v])return MC7_UW_K_CONST;
        uint32_t at=c->def[v];if(!at)return MC7_UW_K_CALC;
        const uint32_t *in=c->w+at;uint32_t op=in[0]&0xffffu,len=in[0]>>16;
        if(op==82){                                                           /* CompositeInsert */
            if(len!=6)return MC7_UW_K_CALC;
            if(in[5]==comp)return mc7_uw_kind(c,in[3]);
            v=in[4];continue;
        }
        if(op==61&&len>=4&&in[3]<c->bound&&c->pc[in[3]]==5)return MC7_UW_K_KEPT;   /* the position as it was */
        if(op==80){uint32_t part=mc7_uw_part(c,in,len,comp);return part?mc7_uw_kind(c,part):MC7_UW_K_CALC;}   /* CompositeConstruct */
        return mc7_uw_kind(c,v);
    }
    return MC7_UW_K_CALC;
}
/* malloc'd module with the squeeze, or NULL; *cls 1 = 3D, 2 = 2D (see above). */
static uint32_t *mc7_uw_vs(const uint32_t *w,size_t nw,size_t *out_n,int *cls){
    *cls=0;
    if(!w||nw<6||w[0]!=0x07230203u)return NULL;
    uint32_t bound=w[3];if(!bound||bound>(1u<<22))return NULL;
    uint32_t entry_fn=0,pos_var=0,pos_struct=0,pos_member=0,block_var=0,t_float=0,t_v4=0,t_int=0,t_bool=0;
    size_t first_fn=0,first_decl=0;bool inputs=false,spec_used=false,w_calc=false,odd=false;unsigned stores=0;
    uint8_t *loc=calloc(bound,1),*sc=calloc(bound,1),*cst=calloc(bound,1),*pc=calloc(bound,1),*vsz=calloc(bound,1);
    uint32_t *ptr_pointee=calloc(bound,4),*ptr_sc=calloc(bound,4),*var_ptr=calloc(bound,4),*def=calloc(bound,4),*cval=calloc(bound,4),*ty=calloc(bound,4);
    uint32_t *out=NULL;
    if(!loc||!sc||!cst||!pc||!vsz||!ptr_pointee||!ptr_sc||!var_ptr||!def||!cval||!ty)goto done;
    mc7_uw_ctx c={.w=w,.bound=bound,.def=def,.ty=ty,.vsz=vsz,.cst=cst,.sc=sc,.pc=pc};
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
        case 20: if(len>=2&&a[0]<bound){vsz[a[0]]=1;if(!t_bool)t_bool=a[0];}break;
        case 22: if(len>=3&&a[0]<bound){vsz[a[0]]=1;if(a[1]==32&&!t_float)t_float=a[0];}break;
        case 21: if(len>=4&&a[0]<bound){vsz[a[0]]=1;if(a[1]==32&&!t_int)t_int=a[0];}break;
        case 23: if(len>=4&&a[0]<bound){vsz[a[0]]=(uint8_t)(a[2]<=4?a[2]:0);if(t_float&&a[1]==t_float&&a[2]==4&&!t_v4)t_v4=a[0];}break;
        case 32: if(len>=4&&a[0]<bound){ptr_sc[a[0]]=a[1];ptr_pointee[a[0]]=a[2];}break;
        case 59: if(len>=4&&a[1]<bound&&a[0]<bound){
                     var_ptr[a[1]]=a[0];sc[a[1]]=(uint8_t)(a[2]<254?a[2]+1:255);
                     if(a[2]==1&&loc[a[1]])inputs=true;
                     if(a[1]==pos_var&&pos_var)pc[a[1]]=5;
                     if(pos_struct&&a[2]==3&&ptr_sc[a[0]]==3&&ptr_pointee[a[0]]==pos_struct&&!block_var)block_var=a[1];
                 }
                 break;
        case 41: case 42: case 44: case 46: case 48: case 49: case 50: case 51: case 52:
                 if(len>=3&&a[1]<bound){cst[a[1]]=1;ty[a[1]]=a[0];}break;                 /* constants, spec constants */
        case 43: if(len>=3&&a[1]<bound){cst[a[1]]=1;ty[a[1]]=a[0];if(len==4)cval[a[1]]=a[2];}break;   /* OpConstant */
        case 54: if(!first_fn)first_fn=i;break;
        case 65: case 66:                                                                  /* OpAccessChain */
                 if(len>=4&&a[1]<bound){
                     def[a[1]]=(uint32_t)i;ty[a[1]]=a[0];
                     uint32_t base=a[2],n=len-4;
                     if(pos_var&&base==pos_var&&n==1&&a[3]<bound&&cst[a[3]]&&cval[a[3]]<4)pc[a[1]]=(uint8_t)(cval[a[3]]+1);
                     if(block_var&&base==block_var&&n>=1&&a[3]<bound&&cst[a[3]]&&cval[a[3]]==pos_member){
                         if(n==1)pc[a[1]]=5;
                         else if(n==2&&a[4]<bound&&cst[a[4]]&&cval[a[4]]<4)pc[a[1]]=(uint8_t)(cval[a[4]]+1);
                         else odd=true;
                     }
                 }
                 break;
        case 61: case 80: case 81: case 82: case 124: if(len>=3&&a[1]<bound){def[a[1]]=(uint32_t)i;ty[a[1]]=a[0];}break;
        case 62: if(len>=3&&a[0]<bound){                                                    /* OpStore */
                     uint8_t k=pc[a[0]];
                     if(block_var&&a[0]==block_var)odd=true;                                  /* the whole gl_PerVertex */
                     else if(k==4){stores++;if(mc7_uw_kind(&c,a[1])==MC7_UW_K_CALC)w_calc=true;}
                     else if(k==5){stores++;if(mc7_uw_vec_kind(&c,a[1],3)==MC7_UW_K_CALC)w_calc=true;}
                     else if(k)stores++;
                 }
                 break;
        default:break;
        }
        if(!first_fn&&!first_decl&&((op>=19&&op<=39)||(op>=41&&op<=52)||op==59))first_decl=i;
        i+=len;
    }
    if(!entry_fn||!first_fn||!first_decl||!t_float||!t_v4||spec_used||odd||!stores)goto done;
    if((!pos_var&&!block_var)||(pos_var&&(!var_ptr[pos_var]||ptr_sc[var_ptr[pos_var]]!=3||ptr_pointee[var_ptr[pos_var]]!=t_v4)))goto done;
    int kind=w_calc?1:inputs&&mc7_uw_ui_on()>0?2:0;
    /* 118.40.81: a projected shader without vertex attributes pulls its
     * vertices from buffers: FC 27's UI (menus, the scene composited into
     * them, the player marker). Its edges stay for any w: 118.40.80 kept
     * them only for w = 1 and the menus kept bars at the sides. */
    bool edge_any=kind==2||(kind==1&&!inputs);
    if(!kind)goto done;
    uint32_t next=bound;
    uint32_t k=next++,p_out_v4=0,c_member=0,new_int=0,c_edge=0,new_bool=0,c_one=0,c_eps=0;
    if(block_var){
        p_out_v4=next++;
        if(!t_int)new_int=t_int=next++;
        c_member=next++;
    }
    c_edge=next++;if(!t_bool)new_bool=t_bool=next++;
    if(!edge_any){c_one=next++;c_eps=next++;}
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
            if(new_bool){uint32_t o[1]={new_bool};mc7_uw_ins(&v,20,o,1);}                                /* OpTypeBool */
            { uint32_t o[3]={t_float,c_edge,0x3f7f7cfeu};mc7_uw_ins(&v,43,o,3); }                         /* 0.998001 = 0.999^2 */
            if(!edge_any){
                { uint32_t o[3]={t_float,c_one,0x3f800000u};mc7_uw_ins(&v,43,o,3); }                      /* 1.0 */
                { uint32_t o[3]={t_float,c_eps,0x322bcc77u};mc7_uw_ins(&v,43,o,3); }                      /* 1e-8 */
            }
        }
        if(op==54&&len>=3)in_entry=a[1]==entry_fn;
        if(op==253&&in_entry){                                                                          /* OpReturn */
            uint32_t ptr=pos_var;
            if(block_var){ptr=next++;uint32_t o[4]={p_out_v4,ptr,block_var,c_member};mc7_uw_ins(&v,65,o,4);}
            uint32_t p=next++,x=next++,xs=next++,xn=xs,p2;
            { uint32_t o[3]={t_v4,p,ptr};mc7_uw_ins(&v,61,o,3); }
            { uint32_t o[4]={t_float,x,p,0};mc7_uw_ins(&v,81,o,4); }
            { uint32_t o[4]={t_float,xs,x,k};mc7_uw_ins(&v,133,o,4); }
            /* On or past a side edge (x * x >= 0.998 w * w) a vertex stays where it is, so a full-screen
             * quad still covers the screen; a 3D shader keeps that only for w = 1 (an orthographic
             * layer: HUD, menus, a movie), never for a projected vertex. */
            {
                uint32_t wc=next++,xx=next++,ww=next++,lim=next++,edge=next++;xn=next++;
                { uint32_t o[4]={t_float,wc,p,3};mc7_uw_ins(&v,81,o,4); }
                { uint32_t o[4]={t_float,xx,x,x};mc7_uw_ins(&v,133,o,4); }
                { uint32_t o[4]={t_float,ww,wc,wc};mc7_uw_ins(&v,133,o,4); }
                { uint32_t o[4]={t_float,lim,ww,c_edge};mc7_uw_ins(&v,133,o,4); }
                { uint32_t o[4]={t_bool,edge,xx,lim};mc7_uw_ins(&v,190,o,4); }                           /* OpFOrdGreaterThanEqual */
                uint32_t keep=edge;
                if(!edge_any){
                    uint32_t d=next++,dd=next++,flat=next++;keep=next++;
                    { uint32_t o[4]={t_float,d,wc,c_one};mc7_uw_ins(&v,131,o,4); }                       /* OpFSub */
                    { uint32_t o[4]={t_float,dd,d,d};mc7_uw_ins(&v,133,o,4); }
                    { uint32_t o[4]={t_bool,flat,dd,c_eps};mc7_uw_ins(&v,184,o,4); }                     /* OpFOrdLessThan */
                    { uint32_t o[4]={t_bool,keep,edge,flat};mc7_uw_ins(&v,167,o,4); }                    /* OpLogicalAnd */
                }
                { uint32_t o[5]={t_float,xn,keep,x,xs};mc7_uw_ins(&v,169,o,5); }                          /* OpSelect */
            }
            p2=next++;
            { uint32_t o[5]={t_v4,p2,xn,p,0};mc7_uw_ins(&v,82,o,5); }
            { uint32_t o[2]={ptr,p2};mc7_uw_ins(&v,62,o,2); }
        }
        for(uint32_t q=0;q<len;q++)mc7_uw_push(&v,w[i+q]);
        i+=len;
    }
    if(v.oom){free(v.w);goto done;}
    v.w[3]=next;out=v.w;*out_n=v.n;*cls=kind;
done:
    free(loc);free(sc);free(cst);free(pc);free(vsz);free(ptr_pointee);free(ptr_sc);free(var_ptr);free(def);free(cval);free(ty);
    return out;
}
/* ---------- modules that carry the constant, and their kind ---------- */
static VkShaderModule mc7_uw_mods[MC7_UW_MODS];
static uint8_t mc7_uw_mod_cls[MC7_UW_MODS];
static pthread_mutex_t mc7_uw_mu=PTHREAD_MUTEX_INITIALIZER;
static unsigned mc7_uw_hash(uint64_t h,unsigned size){return (unsigned)((h*0x9e3779b97f4a7c15ull)>>40)&(size-1);}
static void mc7_uw_remember(VkShaderModule m,int cls){
    if(!m||cls<=0)return;
    pthread_mutex_lock(&mc7_uw_mu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)m,MC7_UW_MODS);
    for(unsigned i=0;i<MC7_UW_MODS;i++,h=(h+1)&(MC7_UW_MODS-1))
        if(!mc7_uw_mods[h]||mc7_uw_mods[h]==m){mc7_uw_mods[h]=m;mc7_uw_mod_cls[h]=(uint8_t)cls;break;}
    pthread_mutex_unlock(&mc7_uw_mu);
}
static int mc7_uw_class(VkShaderModule m){
    if(!m)return 0;
    int r=0;pthread_mutex_lock(&mc7_uw_mu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)m,MC7_UW_MODS);
    for(unsigned i=0;i<MC7_UW_MODS;i++,h=(h+1)&(MC7_UW_MODS-1)){if(!mc7_uw_mods[h])break;if(mc7_uw_mods[h]==m){r=mc7_uw_mod_cls[h];break;}}
    pthread_mutex_unlock(&mc7_uw_mu);return r;
}
/* (backward-shift delete keeps the probe chains whole) */
static void mc7_uw_forget(VkShaderModule m){
    if(!m)return;
    pthread_mutex_lock(&mc7_uw_mu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)m,MC7_UW_MODS);
    for(unsigned i=0;i<MC7_UW_MODS;i++,h=(h+1)&(MC7_UW_MODS-1)){
        if(!mc7_uw_mods[h])break;
        if(mc7_uw_mods[h]==m){
            unsigned j=h;mc7_uw_mods[j]=VK_NULL_HANDLE;mc7_uw_mod_cls[j]=0;
            for(unsigned s=(j+1)&(MC7_UW_MODS-1);mc7_uw_mods[s];s=(s+1)&(MC7_UW_MODS-1)){
                unsigned home=mc7_uw_hash((uint64_t)(uintptr_t)mc7_uw_mods[s],MC7_UW_MODS);
                if(((s-home)&(MC7_UW_MODS-1))>=((s-j)&(MC7_UW_MODS-1))){
                    mc7_uw_mods[j]=mc7_uw_mods[s];mc7_uw_mod_cls[j]=mc7_uw_mod_cls[s];
                    mc7_uw_mods[s]=VK_NULL_HANDLE;mc7_uw_mod_cls[s]=0;j=s;}
            }
            break;
        }
    }
    pthread_mutex_unlock(&mc7_uw_mu);
}
/* ---------- 2D pipelines and their squeezed twins ---------- */
static VkPipeline mc7_uw_pk[MC7_UW_PAIRS],mc7_uw_pv[MC7_UW_PAIRS];
static atomic_uint mc7_uw_npairs;
static pthread_mutex_t mc7_uw_pmu=PTHREAD_MUTEX_INITIALIZER;
static bool mc7_uw_pair_put(VkPipeline p,VkPipeline v){
    bool ok=false;pthread_mutex_lock(&mc7_uw_pmu);
    if(atomic_load(&mc7_uw_npairs)<MC7_UW_PAIRS*3/4){
        unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)p,MC7_UW_PAIRS);
        for(unsigned i=0;i<MC7_UW_PAIRS;i++,h=(h+1)&(MC7_UW_PAIRS-1))
            if(!mc7_uw_pk[h]||mc7_uw_pk[h]==p){if(!mc7_uw_pk[h])atomic_fetch_add(&mc7_uw_npairs,1);mc7_uw_pk[h]=p;mc7_uw_pv[h]=v;ok=true;break;}
    }
    pthread_mutex_unlock(&mc7_uw_pmu);return ok;
}
static VkPipeline mc7_uw_twin(VkPipeline p){
    if(!p||!atomic_load_explicit(&mc7_uw_npairs,memory_order_relaxed))return VK_NULL_HANDLE;
    VkPipeline r=VK_NULL_HANDLE;pthread_mutex_lock(&mc7_uw_pmu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)p,MC7_UW_PAIRS);
    for(unsigned i=0;i<MC7_UW_PAIRS;i++,h=(h+1)&(MC7_UW_PAIRS-1)){if(!mc7_uw_pk[h])break;if(mc7_uw_pk[h]==p){r=mc7_uw_pv[h];break;}}
    pthread_mutex_unlock(&mc7_uw_pmu);return r;
}
static VkPipeline mc7_uw_pair_take(VkPipeline p){
    if(!p||!atomic_load(&mc7_uw_npairs))return VK_NULL_HANDLE;
    VkPipeline r=VK_NULL_HANDLE;pthread_mutex_lock(&mc7_uw_pmu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)p,MC7_UW_PAIRS);
    for(unsigned i=0;i<MC7_UW_PAIRS;i++,h=(h+1)&(MC7_UW_PAIRS-1)){
        if(!mc7_uw_pk[h])break;
        if(mc7_uw_pk[h]==p){
            r=mc7_uw_pv[h];unsigned j=h;mc7_uw_pk[j]=VK_NULL_HANDLE;mc7_uw_pv[j]=VK_NULL_HANDLE;atomic_fetch_sub(&mc7_uw_npairs,1);
            for(unsigned s=(j+1)&(MC7_UW_PAIRS-1);mc7_uw_pk[s];s=(s+1)&(MC7_UW_PAIRS-1)){
                unsigned home=mc7_uw_hash((uint64_t)(uintptr_t)mc7_uw_pk[s],MC7_UW_PAIRS);
                if(((s-home)&(MC7_UW_PAIRS-1))>=((s-j)&(MC7_UW_PAIRS-1))){
                    mc7_uw_pk[j]=mc7_uw_pk[s];mc7_uw_pv[j]=mc7_uw_pv[s];mc7_uw_pk[s]=VK_NULL_HANDLE;mc7_uw_pv[s]=VK_NULL_HANDLE;j=s;}
            }
            break;
        }
    }
    pthread_mutex_unlock(&mc7_uw_pmu);return r;
}
/* ---------- pipelines ---------- */
static _Atomic(PFN_vkCreateGraphicsPipelines) mc7_uw_pipes_next;
/* the vertex stage's specialization with k added into the caller's storage; false if it cannot be */
static bool mc7_uw_spec(const VkGraphicsPipelineCreateInfo *ci,int vs,float k,VkPipelineShaderStageCreateInfo *st,
                        VkSpecializationInfo *sp,VkSpecializationMapEntry *me,uint8_t *data){
    const VkSpecializationInfo *old=ci->pStages[vs].pSpecializationInfo;
    uint32_t ne=old?old->mapEntryCount:0;size_t ds=old?old->dataSize:0;
    if(ne>32||ds>256||(ne&&!old->pMapEntries)||(ds&&!old->pData))return false;
    for(uint32_t e=0;e<ne;e++)if(old->pMapEntries[e].constantID==MC7_UW_SPEC)return false;
    if(ne)memcpy(me,old->pMapEntries,ne*sizeof(VkSpecializationMapEntry));
    if(ds)memcpy(data,old->pData,ds);
    size_t off=(ds+3)&~(size_t)3;
    memcpy(data+off,&k,4);
    me[ne]=(VkSpecializationMapEntry){.constantID=MC7_UW_SPEC,.offset=(uint32_t)off,.size=4};
    *sp=(VkSpecializationInfo){.mapEntryCount=ne+1,.pMapEntries=me,.dataSize=off+4,.pData=data};
    memcpy(st,ci->pStages,ci->stageCount*sizeof(VkPipelineShaderStageCreateInfo));
    st[vs].pSpecializationInfo=sp;
    return true;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines next=atomic_load(&mc7_uw_pipes_next);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=next(dev,cache,n,ci,a,out);
    if(!ci||!n||n>16||!out||mc7_uw_on()<=0)return r;
    /* 118.40.80: every pipeline whose vertex shader carries the constant is
     * made as asked (k = 1: shadow maps, reflections, atlases, cube maps)
     * and once more with k, bound only while the viewport is screen-shaped.
     * 118.40.79 squeezed 3D pipelines with a colour or stencil target
     * wherever they drew: shadow maps with stencil were squeezed, and depth
     * prepasses without stencil were not while their colour passes were. */
    VkPipelineShaderStageCreateInfo st[8];VkSpecializationInfo sp;VkSpecializationMapEntry me[33];uint8_t data[264];
    float k=mc7_uw_k();
    static atomic_uint_fast64_t twins,failed,shadow;
    for(uint32_t i=0;i<n;i++){
        if(!out[i]||!ci[i].pStages||ci[i].stageCount>8)continue;
        int vs=-1;bool other=false;
        for(uint32_t s=0;s<ci[i].stageCount;s++){
            VkShaderStageFlagBits b=ci[i].pStages[s].stage;
            if(b==VK_SHADER_STAGE_VERTEX_BIT)vs=(int)s;
            if(b&(VK_SHADER_STAGE_GEOMETRY_BIT|VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT|VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT))other=true;
        }
        if(vs<0||other||!mc7_uw_class(ci[i].pStages[vs].module))continue;
        /* 118.40.81: a 16-bit depth target is a shadow map (FC 27 and Unreal
         * draw their scenes with 24/32-bit depth): never squeezed, even when
         * its viewport is 16:9 (118.40.80: FC 27's ground shadows moved). */
        const VkPipelineRenderingCreateInfo *ri=NULL;
        for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci[i].pNext;p;p=p->pNext)
            if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)ri=(const VkPipelineRenderingCreateInfo *)p;
        if(ri&&(ri->depthAttachmentFormat==VK_FORMAT_D16_UNORM||ri->depthAttachmentFormat==VK_FORMAT_D16_UNORM_S8_UINT)){
            atomic_fetch_add_explicit(&shadow,1,memory_order_relaxed);continue;}
        if(!mc7_uw_spec(&ci[i],vs,k,st,&sp,me,data))continue;
        VkGraphicsPipelineCreateInfo t=ci[i];
        t.pStages=st;
        t.flags&=~(VkPipelineCreateFlags)VK_PIPELINE_CREATE_DERIVATIVE_BIT;t.basePipelineHandle=VK_NULL_HANDLE;t.basePipelineIndex=-1;
        VkPipeline v=VK_NULL_HANDLE;
        if(next(dev,cache,1,&t,a,&v)!=VK_SUCCESS||!v){atomic_fetch_add_explicit(&failed,1,memory_order_relaxed);continue;}
        if(!mc7_uw_pair_put(out[i],v)){PFN_vkDestroyPipeline d=(PFN_vkDestroyPipeline)vendor_device_proc(dev,"vkDestroyPipeline");if(d)d(dev,v,a);continue;}
        uint64_t q=atomic_fetch_add_explicit(&twins,1,memory_order_relaxed)+1;
        if(q==1||q==10||q==100||q==1000||q==5000)LOGI("P42 ultrawide: %llu pipelines with a squeezed twin for screen-shaped viewports (k %.4f), %llu twins failed, %llu shadow-map pipelines left as drawn",
            (unsigned long long)q,k,(unsigned long long)atomic_load(&failed),(unsigned long long)atomic_load(&shadow));
    }
    return r;
}
/* ---------- command buffers: the twin while the viewport is screen-shaped ---------- */
static _Atomic(PFN_vkCmdBindPipeline) mc7_uw_bind_next;
static _Atomic(PFN_vkCmdBeginRendering) mc7_uw_begin_next,mc7_uw_beginkhr_next;
static _Atomic(PFN_vkCmdEndRendering) mc7_uw_end_next,mc7_uw_endkhr_next;
static _Atomic(PFN_vkBeginCommandBuffer) mc7_uw_cbbegin_next;
static _Atomic(PFN_vkDestroyPipeline) mc7_uw_destroy_next;
static _Atomic(PFN_vkCmdSetViewport) mc7_uw_vp_next;
static _Atomic(PFN_vkCmdSetViewportWithCount) mc7_uw_vpc_next,mc7_uw_vpcext_next;
/* per recording thread: the last few command buffers (the host records one at a time) */
struct mc7_uw_cbs { VkCommandBuffer cb; VkPipeline bound,eff; bool rendering,area,vp_set,vp; };
static _Thread_local struct mc7_uw_cbs mc7_uw_tl[4];
static _Thread_local unsigned mc7_uw_tl_rr;
static struct mc7_uw_cbs *mc7_uw_cb(VkCommandBuffer cb,bool make){
    for(unsigned i=0;i<4;i++)if(mc7_uw_tl[i].cb==cb)return &mc7_uw_tl[i];
    if(!make)return NULL;
    struct mc7_uw_cbs *s=&mc7_uw_tl[mc7_uw_tl_rr++&3u];
    *s=(struct mc7_uw_cbs){.cb=cb};
    return s;
}
/* 16:9 within 3 %, at least 320x180 (either orientation sign) */
static bool mc7_uw_shape(float w,float h){
    w=fabsf(w);h=fabsf(h);
    if(w<320.0f||h<180.0f)return false;
    float a=w/h;
    return a>1.7244f&&a<1.8311f;
}
static bool mc7_uw_screen(const struct mc7_uw_cbs *s){
    return s->rendering&&(s->vp_set?s->vp:s->area);
}
static void mc7_uw_settle(VkCommandBuffer cb,struct mc7_uw_cbs *s){
    if(!s->bound)return;
    VkPipeline t=mc7_uw_screen(s)?mc7_uw_twin(s->bound):VK_NULL_HANDLE,want=t?t:s->bound;
    if(want==s->eff)return;
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_uw_bind_next);
    if(b){b(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,want);s->eff=want;}
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_uw_bind_next);if(!b)return;
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS){b(cb,bp,p);return;}
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    VkPipeline t=mc7_uw_screen(s)?mc7_uw_twin(p):VK_NULL_HANDLE,want=t?t:p;
    b(cb,bp,want);
    s->bound=p;s->eff=want;
}
static void mc7_uw_begin_common(VkCommandBuffer cb,const VkRenderingInfo *ri){
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    s->rendering=true;   /* (the viewport is dynamic state: it carries over) */
    s->area=ri&&ri->layerCount<=1&&!ri->viewMask&&mc7_uw_shape((float)ri->renderArea.extent.width,(float)ri->renderArea.extent.height);
    mc7_uw_settle(cb,s);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_begin(VkCommandBuffer cb,const VkRenderingInfo *ri){
    PFN_vkCmdBeginRendering f=atomic_load(&mc7_uw_begin_next);if(!f)return;
    f(cb,ri);mc7_uw_begin_common(cb,ri);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_beginkhr(VkCommandBuffer cb,const VkRenderingInfo *ri){
    PFN_vkCmdBeginRendering f=atomic_load(&mc7_uw_beginkhr_next);if(!f)return;
    f(cb,ri);mc7_uw_begin_common(cb,ri);
}
static void mc7_uw_end_common(VkCommandBuffer cb){
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,false);if(s)s->rendering=false;
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_end(VkCommandBuffer cb){
    PFN_vkCmdEndRendering f=atomic_load(&mc7_uw_end_next);if(!f)return;
    f(cb);mc7_uw_end_common(cb);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_endkhr(VkCommandBuffer cb){
    PFN_vkCmdEndRendering f=atomic_load(&mc7_uw_endkhr_next);if(!f)return;
    f(cb);mc7_uw_end_common(cb);
}
/* The viewport says what a pass draws: a 3840x1080 target split in two
 * 1920x1080 views is two screens; a 16:9 target with a square viewport is not. */
static void mc7_uw_viewport(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkViewport *v){
    if(first!=0||!n||!v)return;
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    s->vp_set=true;s->vp=mc7_uw_shape(v[0].width,v[0].height);
    mc7_uw_settle(cb,s);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_set_vp(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkViewport *v){
    PFN_vkCmdSetViewport f=atomic_load(&mc7_uw_vp_next);if(!f)return;
    f(cb,first,n,v);mc7_uw_viewport(cb,first,n,v);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_set_vpc(VkCommandBuffer cb,uint32_t n,const VkViewport *v){
    PFN_vkCmdSetViewportWithCount f=atomic_load(&mc7_uw_vpc_next);if(!f)return;
    f(cb,n,v);mc7_uw_viewport(cb,0,n,v);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_set_vpcext(VkCommandBuffer cb,uint32_t n,const VkViewport *v){
    PFN_vkCmdSetViewportWithCount f=atomic_load(&mc7_uw_vpcext_next);if(!f)return;
    f(cb,n,v);mc7_uw_viewport(cb,0,n,v);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_cbbegin(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    PFN_vkBeginCommandBuffer f=atomic_load(&mc7_uw_cbbegin_next);if(!f)return VK_ERROR_INITIALIZATION_FAILED;
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,false);if(s)*s=(struct mc7_uw_cbs){.cb=cb};
    return f(cb,bi);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_destroy(VkDevice dev,VkPipeline p,const VkAllocationCallbacks *a){
    PFN_vkDestroyPipeline f=atomic_load(&mc7_uw_destroy_next);if(!f)return;
    VkPipeline t=mc7_uw_pair_take(p);
    f(dev,p,a);
    if(t)f(dev,t,a);
}
/* ---------- the screen's shape ---------- */
static _Atomic(PFN_vkCreateSwapchainKHR) mc7_uw_swap_next;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_swapchain(VkDevice dev,const VkSwapchainCreateInfoKHR *ci,const VkAllocationCallbacks *a,VkSwapchainKHR *out){
    PFN_vkCreateSwapchainKHR next=atomic_load(&mc7_uw_swap_next);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    if(ci&&ci->imageExtent.width&&ci->imageExtent.height){
        float w=(float)ci->imageExtent.width,h=(float)ci->imageExtent.height,r=w>h?w/h:h/w;
        uint32_t b;memcpy(&b,&r,4);
        if(atomic_exchange(&mc7_uw_aspect_bits,b)!=b)LOGI("P42 ultrawide: screen %ux%u, aspect %.4f, squeeze k %.4f",
            ci->imageExtent.width,ci->imageExtent.height,r,mc7_uw_k());
    }
    return next(dev,ci,a,out);
}
/* The device functions above, in front of what the bridge returns. */
static PFN_vkVoidFunction mc7_uw_route(const char *name,PFN_vkVoidFunction f){
    if(!f||!name||mc7_uw_on()<=0)return f;
#define UWR(n,slot,T,fn) if(!strcmp(name,n)){atomic_store(&slot,(T)f);return (PFN_vkVoidFunction)fn;}
    UWR("vkCreateGraphicsPipelines",mc7_uw_pipes_next,PFN_vkCreateGraphicsPipelines,mc7_uw_pipelines)
    UWR("vkCreateSwapchainKHR",mc7_uw_swap_next,PFN_vkCreateSwapchainKHR,mc7_uw_swapchain)
    UWR("vkCmdBindPipeline",mc7_uw_bind_next,PFN_vkCmdBindPipeline,mc7_uw_bind)
    UWR("vkCmdBeginRendering",mc7_uw_begin_next,PFN_vkCmdBeginRendering,mc7_uw_begin)
    UWR("vkCmdBeginRenderingKHR",mc7_uw_beginkhr_next,PFN_vkCmdBeginRendering,mc7_uw_beginkhr)
    UWR("vkCmdEndRendering",mc7_uw_end_next,PFN_vkCmdEndRendering,mc7_uw_end)
    UWR("vkCmdEndRenderingKHR",mc7_uw_endkhr_next,PFN_vkCmdEndRendering,mc7_uw_endkhr)
    UWR("vkCmdSetViewport",mc7_uw_vp_next,PFN_vkCmdSetViewport,mc7_uw_set_vp)
    UWR("vkCmdSetViewportWithCount",mc7_uw_vpc_next,PFN_vkCmdSetViewportWithCount,mc7_uw_set_vpc)
    UWR("vkCmdSetViewportWithCountEXT",mc7_uw_vpcext_next,PFN_vkCmdSetViewportWithCount,mc7_uw_set_vpcext)
    UWR("vkBeginCommandBuffer",mc7_uw_cbbegin_next,PFN_vkBeginCommandBuffer,mc7_uw_cbbegin)
    UWR("vkDestroyPipeline",mc7_uw_destroy_next,PFN_vkDestroyPipeline,mc7_uw_destroy)
#undef UWR
    return f;
}
