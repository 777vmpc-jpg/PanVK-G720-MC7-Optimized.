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
#include <sys/prctl.h>
#include "mc7_display.h"
#include "mc7_fc160.h"

enum { MC7_UW_SPEC=19779, MC7_UW_MODS=32768, MC7_UW_PAIRS=16384 };
#ifndef MC7_UW_BUILD
#define MC7_UW_BUILD 0
#endif
/* P79: Decide only after the game environment is available. The
 * launcher's Vulkan check has no title and must not cache a decision. */
static int mc7_uw_on(void){
    static atomic_int on=-1;
    int v=atomic_load_explicit(&on,memory_order_acquire);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    if(!mc7_display_enabled()){
        /* Fit at launch takes the unmodified 159 route. A launch probe
         * can run before either the title or the final host revision. */
        if(!fc160_launch())return 0;
        if(!atomic_exchange(&fc160_enabled,true))
            LOGI("MC7 160 FC Stretch armed, waiting for 20:9 and fresh stadium passes");
        atomic_store_explicit(&on,2,memory_order_release);
        return 2;
    }
    const char *e=getenv("MC7_UW");
    const char *tmp=getenv("DM_TEMP"),*build=getenv("DM_BUILD_COMMIT");
    if((!tmp||!*tmp||!build||!*build)&&!e)return 0;
    enum mc7_display_mode mode=mc7_display_prepare();
    /* Preparation can replace MC7_UW, invalidating the previous pointer. */
    e=getenv("MC7_UW");
    if(mode==MC7_DISPLAY_NATIVE||mode==MC7_DISPLAY_FC||
       mc7_fc_camera_selected()||mc7_fc_camera_plan_active())v=0;
    else v=e?strcmp(e,"0")!=0:(mode==MC7_DISPLAY_SHADER||MC7_UW_BUILD);
    int pending=-1;
    if(atomic_compare_exchange_strong(&on,&pending,v)){
        const char *shape=getenv("DM_VK_PICTURE_ASPECT");
        LOGI("P79 display shape=%s route=%s host=%.12s (MC7_AUTO_20_9=0 uses launcher defaults)",
            shape?shape:"host",v?"shader":mode==MC7_DISPLAY_NATIVE?"native":
            mode==MC7_DISPLAY_FC?"FC27 camera unverified":"host",build?build:"unknown");
    }
    return atomic_load(&on);
}
static int mc7_uw_ui_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(mc7_uw_on()<=0||fc160_active()||mc7_witcher_wide())return 0;
    const char *e=getenv("MC7_UW_UI");
    v=e?strcmp(e,"0")!=0:mc7_display_20_9(getenv("DM_VK_PICTURE_ASPECT"));
    atomic_store(&on,v);
    LOGI("P42 ultrawide 2D layers (HUD, menus, markers) on screen-shaped targets: %s (MC7_UW_UI=0/1)",v?"on":"off");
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
    if(fc160_active()||mc7_witcher_wide())return 16.0f/20.0f;
    float a=0.0f;
    const char *e=getenv("MC7_UW_ASPECT");int w=0,h=0;
    if(e&&sscanf(e,"%d:%d",&w,&h)==2&&w>0&&h>0)a=(float)w/(float)h;
    /* The fitted picture can differ from the physical panel (e.g. 21:9). */
    if(a<=0.0f&&mc7_display_20_9(getenv("DM_VK_PICTURE_ASPECT")))a=20.0f/9.0f;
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
    /* A NULL length requests classification only. Never emit a
     * specialization constant or any code for the FC camera trace. */
    if(!out_n){*cls=w_calc&&inputs?1:0;goto done;}
    if(fc160_active()&&!inputs)goto done; /* Pulled markers share this path. */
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
/* A game can bind the same pipeline hundreds of times per frame.
 * Cache both hits and misses per recording thread. Invalidate the slot
 * on insert and removal, including when Vulkan recycles a handle. */
enum { MC7_UW_MEMO=64 };
static atomic_uint_fast64_t mc7_uw_epoch[MC7_UW_MEMO];
struct mc7_uw_memo { VkPipeline p,twin;uint64_t epoch; };
static _Thread_local struct mc7_uw_memo mc7_uw_recent[MC7_UW_MEMO];
static unsigned mc7_uw_slot(VkPipeline p){
    return mc7_uw_hash((uint64_t)(uintptr_t)p,MC7_UW_MEMO);
}
static bool mc7_uw_pair_put(VkPipeline p,VkPipeline v){
    bool ok=false;pthread_mutex_lock(&mc7_uw_pmu);
    if(atomic_load(&mc7_uw_npairs)<MC7_UW_PAIRS*3/4){
        unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)p,MC7_UW_PAIRS);
        for(unsigned i=0;i<MC7_UW_PAIRS;i++,h=(h+1)&(MC7_UW_PAIRS-1))
            if(!mc7_uw_pk[h]||mc7_uw_pk[h]==p){if(!mc7_uw_pk[h])atomic_fetch_add(&mc7_uw_npairs,1);mc7_uw_pk[h]=p;mc7_uw_pv[h]=v;ok=true;break;}
    }
    if(ok)atomic_fetch_add_explicit(&mc7_uw_epoch[mc7_uw_slot(p)],1,memory_order_release);
    pthread_mutex_unlock(&mc7_uw_pmu);return ok;
}
static VkPipeline mc7_uw_twin(VkPipeline p){
    if(!p||!atomic_load_explicit(&mc7_uw_npairs,memory_order_relaxed))return VK_NULL_HANDLE;
    const unsigned slot=mc7_uw_slot(p);
    struct mc7_uw_memo *entry=&mc7_uw_recent[slot];
    if(entry->p==p&&entry->epoch==atomic_load_explicit(&mc7_uw_epoch[slot],memory_order_acquire))
        return entry->twin;
    VkPipeline r=VK_NULL_HANDLE;pthread_mutex_lock(&mc7_uw_pmu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)p,MC7_UW_PAIRS);
    for(unsigned i=0;i<MC7_UW_PAIRS;i++,h=(h+1)&(MC7_UW_PAIRS-1)){if(!mc7_uw_pk[h])break;if(mc7_uw_pk[h]==p){r=mc7_uw_pv[h];break;}}
    *entry=(struct mc7_uw_memo){p,r,atomic_load_explicit(&mc7_uw_epoch[slot],memory_order_relaxed)};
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
    if(r)atomic_fetch_add_explicit(&mc7_uw_epoch[mc7_uw_slot(p)],1,memory_order_release);
    pthread_mutex_unlock(&mc7_uw_pmu);return r;
}
/* ---------- classic render passes that draw into 16-bit depth ----------
 * 118.40.118: the shadow-map test below (118.40.81) read the depth format
 * from VkPipelineRenderingCreateInfo, which a pipeline made for a classic
 * render pass does not use (FC 27 runs with DM_VK_CLASSIC_RP=1 since
 * 118.40.84). Kept here per render pass: a bit per subpass (the first 32)
 * whose depth attachment is D16_UNORM or D16_UNORM_S8_UINT; passes without
 * one are not stored. */
enum { MC7_UW_RPS=4096 };
static VkRenderPass mc7_uw_rpk[MC7_UW_RPS];
static uint32_t mc7_uw_rpv[MC7_UW_RPS];
static unsigned mc7_uw_rpn;
static atomic_uint mc7_uw_rp_any;
static pthread_mutex_t mc7_uw_rpmu=PTHREAD_MUTEX_INITIALIZER;
static bool mc7_uw_fmt_d16(VkFormat f){return f==VK_FORMAT_D16_UNORM||f==VK_FORMAT_D16_UNORM_S8_UINT;}
/* mask 0 forgets the pass (a handle can come back for another pass) */
static void mc7_uw_rp_set(VkRenderPass rp,uint32_t mask){
    if(!rp||(!mask&&!atomic_load_explicit(&mc7_uw_rp_any,memory_order_relaxed)))return;
    pthread_mutex_lock(&mc7_uw_rpmu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)rp,MC7_UW_RPS);
    if(mask){
        for(unsigned i=0;i<MC7_UW_RPS;i++,h=(h+1)&(MC7_UW_RPS-1)){
            if(mc7_uw_rpk[h]==rp){mc7_uw_rpv[h]=mask;break;}
            if(!mc7_uw_rpk[h]){
                if(mc7_uw_rpn>=MC7_UW_RPS*3/4)break;   /* full: that pass is drawn as before */
                mc7_uw_rpk[h]=rp;mc7_uw_rpv[h]=mask;mc7_uw_rpn++;
                atomic_store_explicit(&mc7_uw_rp_any,1,memory_order_relaxed);break;}
        }
    }else{
        for(unsigned i=0;i<MC7_UW_RPS;i++,h=(h+1)&(MC7_UW_RPS-1)){
            if(!mc7_uw_rpk[h])break;
            if(mc7_uw_rpk[h]!=rp)continue;
            unsigned j=h;mc7_uw_rpk[j]=VK_NULL_HANDLE;mc7_uw_rpv[j]=0;mc7_uw_rpn--;
            for(unsigned s=(j+1)&(MC7_UW_RPS-1);mc7_uw_rpk[s];s=(s+1)&(MC7_UW_RPS-1)){
                unsigned home=mc7_uw_hash((uint64_t)(uintptr_t)mc7_uw_rpk[s],MC7_UW_RPS);
                if(((s-home)&(MC7_UW_RPS-1))>=((s-j)&(MC7_UW_RPS-1))){
                    mc7_uw_rpk[j]=mc7_uw_rpk[s];mc7_uw_rpv[j]=mc7_uw_rpv[s];mc7_uw_rpk[s]=VK_NULL_HANDLE;mc7_uw_rpv[s]=0;j=s;}
            }
            break;
        }
    }
    pthread_mutex_unlock(&mc7_uw_rpmu);
}
/* In scoped mode use bit 31 as a positive tag for a single, known
 * scene-depth subpass. Multi-subpass targets are never candidates. */
#define FC160_SCENE_PASS (1u<<31)
static uint32_t mc7_uw_rp_flags(VkRenderPass rp){
    if(!rp||!atomic_load_explicit(&mc7_uw_rp_any,memory_order_relaxed))return false;
    uint32_t m=0;
    pthread_mutex_lock(&mc7_uw_rpmu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)rp,MC7_UW_RPS);
    for(unsigned i=0;i<MC7_UW_RPS;i++,h=(h+1)&(MC7_UW_RPS-1)){if(!mc7_uw_rpk[h])break;if(mc7_uw_rpk[h]==rp){m=mc7_uw_rpv[h];break;}}
    pthread_mutex_unlock(&mc7_uw_rpmu);
    return m;
}
static bool mc7_uw_rp_d16(VkRenderPass rp,uint32_t subpass){
    return subpass<32&&((mc7_uw_rp_flags(rp)>>subpass)&1u);
}
static _Atomic(PFN_vkCreateRenderPass) mc7_uw_crp_next;
static _Atomic(PFN_vkCreateRenderPass2) mc7_uw_crp2_next,mc7_uw_crp2khr_next;
static _Atomic(PFN_vkDestroyRenderPass) mc7_uw_drp_next;
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_crp(VkDevice d,const VkRenderPassCreateInfo *ci,const VkAllocationCallbacks *a,VkRenderPass *rp){
    PFN_vkCreateRenderPass f=atomic_load(&mc7_uw_crp_next);if(!f)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=f(d,ci,a,rp);
    if(r==VK_SUCCESS&&ci&&rp){
        uint32_t m=0;
        for(uint32_t s=0;s<ci->subpassCount&&s<32&&ci->pSubpasses;s++){
            const VkAttachmentReference *ds=ci->pSubpasses[s].pDepthStencilAttachment;
            if(ds&&ds->attachment<ci->attachmentCount&&ci->pAttachments&&mc7_uw_fmt_d16(ci->pAttachments[ds->attachment].format))m|=1u<<s;
        }
        if(fc160_active()&&ci->subpassCount==1&&ci->pSubpasses&&ci->pAttachments&&!ci->pNext){
            const VkAttachmentReference *ds=ci->pSubpasses[0].pDepthStencilAttachment;
            if(ds&&ds->attachment<ci->attachmentCount&&fc160_depth(ci->pAttachments[ds->attachment].format))m=FC160_SCENE_PASS;
        }
        mc7_uw_rp_set(*rp,m);
    }
    return r;
}
static void mc7_uw_crp2_note(const VkRenderPassCreateInfo2 *ci,VkRenderPass rp){
    uint32_t m=0;
    for(uint32_t s=0;s<ci->subpassCount&&s<32&&ci->pSubpasses;s++){
        const VkAttachmentReference2 *ds=ci->pSubpasses[s].pDepthStencilAttachment;
        if(ds&&ds->attachment<ci->attachmentCount&&ci->pAttachments&&mc7_uw_fmt_d16(ci->pAttachments[ds->attachment].format))m|=1u<<s;
    }
    if(fc160_active()&&ci->subpassCount==1&&ci->pSubpasses&&ci->pAttachments&&!ci->pNext&&!ci->pSubpasses[0].viewMask){
        const VkAttachmentReference2 *ds=ci->pSubpasses[0].pDepthStencilAttachment;
        if(ds&&ds->attachment<ci->attachmentCount&&fc160_depth(ci->pAttachments[ds->attachment].format))m=FC160_SCENE_PASS;
    }
    mc7_uw_rp_set(rp,m);
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_crp2(VkDevice d,const VkRenderPassCreateInfo2 *ci,const VkAllocationCallbacks *a,VkRenderPass *rp){
    PFN_vkCreateRenderPass2 f=atomic_load(&mc7_uw_crp2_next);if(!f)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=f(d,ci,a,rp);
    if(r==VK_SUCCESS&&ci&&rp)mc7_uw_crp2_note(ci,*rp);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_crp2khr(VkDevice d,const VkRenderPassCreateInfo2 *ci,const VkAllocationCallbacks *a,VkRenderPass *rp){
    PFN_vkCreateRenderPass2 f=atomic_load(&mc7_uw_crp2khr_next);if(!f)return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r=f(d,ci,a,rp);
    if(r==VK_SUCCESS&&ci&&rp)mc7_uw_crp2_note(ci,*rp);
    return r;
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_drp(VkDevice d,VkRenderPass rp,const VkAllocationCallbacks *a){
    mc7_uw_rp_set(rp,0);
    PFN_vkDestroyRenderPass f=atomic_load(&mc7_uw_drp_next);if(f)f(d,rp,a);
}
/* ---------- pipelines ---------- */
static _Atomic(PFN_vkCreateGraphicsPipelines) mc7_uw_pipes_next;
/* ---------- fragment shaders that rebuild a position from the pixel ----------
 * 118.40.82: FC 27's shadow mask (5eaf3662815ee289), its light passes
 * (e8168b95c6eede16, 021a26dd10ffbdda, dddcd506038cd9b3, ...) take the
 * pixel's NDC x as fma(gl_FragCoord.x / size, 2, -1) and multiply it into
 * a matrix (back to the world, or straight into the shadow map). In a
 * squeezed picture that pixel shows the scene at NDC x / k: the shadows
 * stood away from the players toward the sides. Each such value (made from
 * gl_FragCoord.x, not from a texture or an input, used only in arithmetic)
 * is multiplied by a specialization constant (SpecId 19780, 1.0 unless the
 * twin sets 1 / k). Texture reads at the pixel keep the pixel. */
enum { MC7_UW_SPEC_INV=19780 };
static bool mc7_uw_fs_idpos(uint32_t op,unsigned p,unsigned len){
    switch(op){
    case 129: case 131: case 133: case 136: case 142: case 148: return p==2||p==3;
    case 127: return p==2;
    case 12: return p>=4;
    case 80: return p>=2;
    case 169: return p==3||p==4;
    case 245: return p>=2&&!(p&1u);
    default: return op>=180&&op<=191&&(p==2||p==3);
    }
    (void)len;
}
static bool mc7_uw_fs_nores(uint32_t op){
    switch(op){
    case 62: case 63: case 99: case 228: case 224: case 225: case 246: case 247: case 248: case 249: case 250:
    case 251: case 252: case 253: case 254: case 255: case 56: case 8: case 317: case 4416: case 5380: return true;
    default: return false;
    }
}
static uint32_t *mc7_uw_fs(const uint32_t *w,size_t nw,size_t *out_n,unsigned *count){
    *count=0;
    /* All 22 candidate fragment modules in this pack were paired with
     * the same fullscreen pass. Inverse X can push normalized coordinates
     * out of range on the outer 10% of each side. Keep screen UVs native. */
    if(mc7_witcher_wide())return NULL;
    if(!w||nw<6||w[0]!=0x07230203u)return NULL;
    uint32_t bound=w[3];if(!bound||bound>(1u<<22))return NULL;
    bool frag=false,fc=false;
    for(size_t i=5;i<nw;){uint32_t op=w[i]&0xffffu,len=w[i]>>16;if(!len||i+len>nw)return NULL;
        if(op==15&&len>=3&&w[i+1]==4)frag=true;
        if(op==71&&len>=4&&w[i+2]==11&&w[i+3]==15)fc=true;
        if(op==54)break;
        i+=len;}
    if(!frag||!fc)return NULL;
    enum { TX=1, TS=2 };
    uint8_t *t=calloc(bound,1),*vt=calloc(bound,1),*fcv=calloc(bound,1),*fcp=calloc(bound,1),*fvec=calloc(bound,1),*cst=calloc(bound,1),*cand=calloc(bound,1);
    uint32_t *base=calloc(bound,4),*cval=calloc(bound,4),*cty=calloc(bound,4),*sc=calloc(bound,4),*repl=calloc(bound,4);
    uint32_t *fn_first=calloc(bound,4),*fn_np=calloc(bound,4),*plist=calloc(bound,4);uint32_t nplist=0;
    uint32_t *out=NULL;
    if(!t||!vt||!fcv||!fcp||!fvec||!cst||!cand||!base||!cval||!cty||!sc||!repl||!fn_first||!fn_np||!plist)goto done;
    uint32_t glsl=0,t_float=0;size_t first_fn=0,first_decl=0;bool spec_used=false;
    /* declarations, FragCoord pointers, function parameters */
    {uint32_t cur_fn=0;
    for(size_t i=5;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        switch(op){
        case 11: if(len>=6&&!glsl&&!memcmp(a+1,"GLSL.std.450",12))glsl=a[0];break;
        case 22: if(len>=3&&a[1]==32&&!t_float)t_float=a[0];break;
        case 71: if(len>=4&&a[0]<bound&&a[1]==11&&a[2]==15)fcv[a[0]]=1;
                 if(len>=4&&a[1]==1&&a[2]==MC7_UW_SPEC_INV)spec_used=true;
                 break;
        case 43: if(len>=4&&a[1]<bound){cst[a[1]]=1;cval[a[1]]=a[2];cty[a[1]]=a[0];}break;
        case 59: if(len>=4&&a[1]<bound)sc[a[1]]=a[2]+1;break;
        case 65: case 66: if(len>=4&&a[1]<bound&&a[2]<bound){
                     uint32_t b=base[a[2]]?base[a[2]]:a[2];base[a[1]]=b;
                     if(fcv[b]&&len==5&&a[3]<bound)fcp[a[1]]=cst[a[3]]&&cval[a[3]]==0?1:2;}
                 break;
        case 54: if(!first_fn)first_fn=i;cur_fn=len>=3&&a[1]<bound?a[1]:0;if(cur_fn)fn_first[cur_fn]=nplist;break;
        case 55: if(len>=3&&a[1]<bound&&cur_fn&&nplist<bound){plist[nplist++]=a[1];fn_np[cur_fn]++;}break;
        default:break;
        }
        if(!first_fn&&!first_decl&&((op>=19&&op<=39)||(op>=41&&op<=52)||op==59))first_decl=i;
        i+=len;
    }}
    if(!glsl||!t_float||!first_fn||!first_decl||spec_used)goto done;
    /* taint to a fixed point: TX from gl_FragCoord.x, TS from texture reads and other inputs */
    for(int it=0;it<16;it++){
        bool ch=false;
        for(size_t i=first_fn;i<nw;){
            uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
            if(op==62&&len>=3&&a[0]<bound&&a[1]<bound){uint32_t b=base[a[0]]?base[a[0]]:a[0];
                if(b<bound&&(vt[b]|t[a[1]])!=vt[b]){vt[b]|=t[a[1]];ch=true;}}
            else if(op==57&&len>=4){   /* a call: its arguments into the callee's parameters */
                uint32_t f=a[2];uint8_t u=0;
                for(unsigned j=3;j<len-1;j++)if(a[j]<bound){uint8_t x=t[a[j]]|vt[a[j]];u|=x;
                    if(f<bound&&j-3<fn_np[f]){uint32_t q=plist[fn_first[f]+j-3];
                        if(q<bound&&(t[q]|x)!=t[q]){t[q]|=x;vt[q]|=x;ch=true;}}}
                if(a[1]<bound&&(t[a[1]]|u)!=t[a[1]]){t[a[1]]|=u;ch=true;}
            }
            else if(!mc7_uw_fs_nores(op)&&op!=54&&op!=55&&op!=59&&op!=248&&len>=3&&a[1]<bound){
                uint32_t r=a[1];uint8_t x=0;
                if(op==61){uint32_t ptr=a[2],b=ptr<bound&&base[ptr]?base[ptr]:ptr;
                    if(b<bound&&fcv[b]){if(ptr==b){fvec[r]=1;x=TX;}else if(fcp[ptr]==1)x=TX;}
                    else if(b<bound){x=vt[b];if(sc[b]==2)x|=TS;}}
                else if(op==81&&len>=4&&a[2]<bound){if(fvec[a[2]])x=len>=5&&a[3]==0?TX:0;else x=t[a[2]];}
                else if(op>=87&&op<=98)x=TS;
                else for(unsigned j=2;j<len-1;j++)if(a[j]<bound)x|=t[a[j]];
                if((t[r]|x)!=t[r]){t[r]|=x;ch=true;}
            }
            i+=len;
        }
        if(!ch)break;
    }
    /* candidates: fma(x, 2.0, -1.0) with x from gl_FragCoord.x alone */
    unsigned nc=0;
    for(size_t i=first_fn;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(op==12&&len==8&&a[2]==glsl&&a[3]==50&&a[1]<bound&&a[4]<bound&&a[5]<bound&&a[6]<bound&&
           (t[a[4]]&TX)&&!(t[a[4]]&TS)&&cst[a[5]]&&cval[a[5]]==0x40000000u&&cty[a[5]]==t_float&&
           cst[a[6]]&&cval[a[6]]==0xbf800000u&&cty[a[6]]==t_float){cand[a[1]]=1;nc++;}
        i+=len;
    }
    if(!nc)goto done;
    /* every use in arithmetic, else the value is left alone */
    for(size_t i=first_fn;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        for(unsigned j=0;j+1<len;j++){
            uint32_t id=a[j];
            if(id>=bound||!cand[id])continue;
            if(j==1&&!mc7_uw_fs_nores(op))continue;   /* its own result */
            if(!mc7_uw_fs_idpos(op,j,len)){cand[id]=0;nc--;}
        }
        i+=len;
    }
    if(!nc)goto done;
    uint32_t next=bound,kinv=next++;
    for(uint32_t id=0;id<bound;id++)if(cand[id])repl[id]=next++;
    mc7_uw_vec v={0};
    for(size_t i=0;i<5;i++)mc7_uw_push(&v,w[i]);
    for(size_t i=5;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(i==first_decl){uint32_t o[3]={kinv,1,MC7_UW_SPEC_INV};mc7_uw_ins(&v,71,o,3);}
        if(i==first_fn){uint32_t o[3]={t_float,kinv,0x3f800000u};mc7_uw_ins(&v,50,o,3);}
        mc7_uw_push(&v,w[i]);
        for(unsigned j=0;j+1<len;j++){
            uint32_t id=a[j];
            if(i>=first_fn&&id<bound&&cand[id]&&!(j==1&&!mc7_uw_fs_nores(op))&&mc7_uw_fs_idpos(op,j,len))id=repl[id];
            mc7_uw_push(&v,id);
        }
        if(i>=first_fn&&op==12&&len>=3&&a[1]<bound&&cand[a[1]]){uint32_t o[4]={t_float,repl[a[1]],a[1],kinv};mc7_uw_ins(&v,133,o,4);}
        i+=len;
    }
    if(v.oom){free(v.w);goto done;}
    v.w[3]=next;out=v.w;*out_n=v.n;*count=nc;
done:
    free(t);free(vt);free(fcv);free(fcp);free(fvec);free(cst);free(cand);
    free(base);free(cval);free(cty);free(sc);free(repl);free(fn_first);free(fn_np);free(plist);
    return out;
}
/* ---------- FC 27: the squeeze only in matches ----------
 * 118.40.82: its intro, title screen and menus draw scenes that end at the
 * 16:9 edges (a room, a logo): squeezed, they left bars at the sides. The
 * twins are bound only while a match is on screen (the crowd's vertex shader
 * e38404aa6d2bcaa9 drawn in the last 10 s; MC7_UW_GATE=0 binds them always). */
static VkShaderModule mc7_uw_gate_mods[8];
static _Atomic(VkPipeline) mc7_uw_gate_pipes[64];
static atomic_uint mc7_uw_gate_n;
static _Atomic int64_t mc7_uw_gate_ns;
static pthread_mutex_t mc7_uw_gate_mu=PTHREAD_MUTEX_INITIALIZER;
static int mc7_uw_gate_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(mc7_uw_on()<=0)return 0;
    const char *e=getenv("MC7_UW_GATE");
    v=e?strcmp(e,"0")!=0:p1_title("/0100C49025D3E000");
    atomic_store(&on,v);
    LOGI("P42 ultrawide only in matches (twins bound while the crowd is drawn): %s (MC7_UW_GATE=0/1)",v?"on":"off");
    return v;
}
static void mc7_uw_gate_module(VkShaderModule m,uint64_t h){
    if(!m||h!=0xe38404aa6d2bcaa9ull)return;
    pthread_mutex_lock(&mc7_uw_gate_mu);
    for(unsigned i=0;i<8;i++)if(!mc7_uw_gate_mods[i]){mc7_uw_gate_mods[i]=m;break;}
    pthread_mutex_unlock(&mc7_uw_gate_mu);
}
static bool mc7_uw_gate_is_module(VkShaderModule m){
    bool r=false;pthread_mutex_lock(&mc7_uw_gate_mu);
    for(unsigned i=0;i<8;i++)if(m&&mc7_uw_gate_mods[i]==m){r=true;break;}
    pthread_mutex_unlock(&mc7_uw_gate_mu);return r;
}
static void mc7_uw_gate_pipe(VkPipeline p){
    unsigned k=atomic_fetch_add(&mc7_uw_gate_n,1);
    if(k<64)atomic_store(&mc7_uw_gate_pipes[k],p);
}
static int64_t mc7_uw_now(void){struct timespec ts;clock_gettime(CLOCK_MONOTONIC_COARSE,&ts);return (int64_t)ts.tv_sec*1000000000+ts.tv_nsec;}
static void mc7_uw_gate_seen(VkPipeline p){
    unsigned n=atomic_load_explicit(&mc7_uw_gate_n,memory_order_relaxed);if(n>64)n=64;
    for(unsigned i=0;i<n;i++)if(atomic_load_explicit(&mc7_uw_gate_pipes[i],memory_order_relaxed)==p){
        int64_t now=mc7_uw_now(),old=atomic_exchange(&mc7_uw_gate_ns,now);
        if(now-old>10000000000ll)LOGI("P42 ultrawide: a match is on screen, twins bound");
        break;}
}
/* 118.40.118: a second sign of a match, for packs whose crowd shader is not
 * e38404aa6d2bcaa9 (Peanuts Native 2.0's pack for update 655360 has its own
 * translation): the crowd's row images refreshed (P47 mirror). The includer
 * sets the counter; none in the unit test. */
static unsigned long long (*mc7_uw_crowd_count)(void);
static atomic_ullong mc7_uw_crowd_last;
static bool mc7_uw_gate_open(void){
    if(mc7_uw_gate_on()<=0)return true;
    if(mc7_uw_crowd_count){
        unsigned long long c=mc7_uw_crowd_count(),o=atomic_load_explicit(&mc7_uw_crowd_last,memory_order_relaxed);
        if(c!=o&&atomic_compare_exchange_strong(&mc7_uw_crowd_last,&o,c)){
            int64_t now=mc7_uw_now(),old=atomic_exchange(&mc7_uw_gate_ns,now);
            if(now-old>10000000000ll)LOGI("P42 ultrawide: a match is on screen (crowd rows refreshed), twins bound");
        }
    }
    int64_t last=atomic_load_explicit(&mc7_uw_gate_ns,memory_order_relaxed);
    return last&&mc7_uw_now()-last<10000000000ll;
}
/* the stage's specialization with one constant added into the caller's storage; false if it cannot be */
static bool mc7_uw_spec(const VkPipelineShaderStageCreateInfo *stage,uint32_t id,float k,
                        VkSpecializationInfo *sp,VkSpecializationMapEntry *me,uint8_t *data){
    const VkSpecializationInfo *old=stage->pSpecializationInfo;
    uint32_t ne=old?old->mapEntryCount:0;size_t ds=old?old->dataSize:0;
    if(ne>32||ds>256||(ne&&!old->pMapEntries)||(ds&&!old->pData))return false;
    for(uint32_t e=0;e<ne;e++)if(old->pMapEntries[e].constantID==id)return false;
    if(ne)memcpy(me,old->pMapEntries,ne*sizeof(VkSpecializationMapEntry));
    if(ds)memcpy(data,old->pData,ds);
    size_t off=(ds+3)&~(size_t)3;
    memcpy(data+off,&k,4);
    me[ne]=(VkSpecializationMapEntry){.constantID=id,.offset=(uint32_t)off,.size=4};
    *sp=(VkSpecializationInfo){.mapEntryCount=ne+1,.pMapEntries=me,.dataSize=off+4,.pData=data};
    return true;
}
/* one twin: its create info and storage, made on a thread of its own when the caller waits for it */
struct mc7_uw_job {
    PFN_vkCreateGraphicsPipelines next; VkDevice dev; VkPipelineCache cache; const VkAllocationCallbacks *a;
    VkGraphicsPipelineCreateInfo ci; VkPipelineShaderStageCreateInfo st[8];
    VkSpecializationInfo sp[2]; VkSpecializationMapEntry me[2][33]; uint8_t data[2][264];
    VkPipeline out; VkResult r; pthread_t th; bool threaded,want;
};
static void *mc7_uw_job_run(void *p){
    struct mc7_uw_job *j=p;
    j->r=j->next(j->dev,j->cache,1,&j->ci,j->a,&j->out);
    return NULL;
}
/* The host's background builders ahead of time ("vk-prewarm") make the twin
 * after the pipeline; a thread that waits for its pipeline gets both at once. */
static bool mc7_uw_waiting_thread(void){
    static _Thread_local int w=-1;
    if(w<0){char nm[32]={0};w=prctl(PR_GET_NAME,(unsigned long)nm,0,0,0)!=0||strncmp(nm,"vk-prewarm",10)!=0;}
    return w;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines next=atomic_load(&mc7_uw_pipes_next);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    if(!ci||!n||n>16||!out||mc7_uw_on()<=0)return next(dev,cache,n,ci,a,out);
    /* 118.40.80: every pipeline whose vertex shader carries the constant is
     * made as asked (k = 1: shadow maps, reflections, atlases, cube maps)
     * and once more with k, bound only while the viewport is screen-shaped.
     * 118.40.82: also pipelines whose fragment shader rebuilds a position from
     * the pixel (1 / k there), and the twin is made beside the pipeline. */
    const bool scoped=fc160_active();
    float k=mc7_uw_k();
    if(k>=1.0f)return next(dev,cache,n,ci,a,out);
    static atomic_uint_fast64_t twins,failed,shadow;
    struct mc7_uw_job *jobs[16]={0};
    bool gate[16]={0};
    for(uint32_t i=0;i<n;i++){
        if(!ci[i].pStages||ci[i].stageCount>8)continue;
        int vs=-1,fs=-1;bool other=false;
        for(uint32_t s=0;s<ci[i].stageCount;s++){
            VkShaderStageFlagBits b=ci[i].pStages[s].stage;
            if(b==VK_SHADER_STAGE_VERTEX_BIT)vs=(int)s;
            if(b==VK_SHADER_STAGE_FRAGMENT_BIT)fs=(int)s;
            if(b&(VK_SHADER_STAGE_GEOMETRY_BIT|VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT|VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT))other=true;
        }
        if(vs<0||other)continue;
        int vc=mc7_uw_class(ci[i].pStages[vs].module),fc=fs>=0?mc7_uw_class(ci[i].pStages[fs].module):0;
        if(scoped&&(vc!=1||!fc160_pipeline(ci+i)||
            (ci[i].renderPass&&mc7_uw_rp_flags(ci[i].renderPass)!=FC160_SCENE_PASS)))continue;
        gate[i]=!scoped&&mc7_uw_gate_is_module(ci[i].pStages[vs].module);
        bool vsq=vc==1||vc==2,fsq=fc==3;
        if(!vsq&&!fsq)continue;
        /* 118.40.81: a 16-bit depth target is a shadow map (FC 27 and Unreal
         * draw their scenes with 24/32-bit depth): never squeezed, even when
         * its viewport is 16:9 (118.40.80: FC 27's ground shadows moved). */
        const VkPipelineRenderingCreateInfo *ri=NULL;
        for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci[i].pNext;p;p=p->pNext)
            if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)ri=(const VkPipelineRenderingCreateInfo *)p;
        /* 118.40.118: a classic render pass names its depth in the pass */
        if(ci[i].renderPass?mc7_uw_rp_d16(ci[i].renderPass,ci[i].subpass):ri&&mc7_uw_fmt_d16(ri->depthAttachmentFormat)){
            atomic_fetch_add_explicit(&shadow,1,memory_order_relaxed);continue;}
        struct mc7_uw_job *j=calloc(1,sizeof(*j));if(!j)continue;
        memcpy(j->st,ci[i].pStages,ci[i].stageCount*sizeof(VkPipelineShaderStageCreateInfo));
        bool ok=true;
        if(vsq){ok=mc7_uw_spec(&ci[i].pStages[vs],MC7_UW_SPEC,k,&j->sp[0],j->me[0],j->data[0]);j->st[vs].pSpecializationInfo=&j->sp[0];}
        if(ok&&fsq){ok=mc7_uw_spec(&ci[i].pStages[fs],MC7_UW_SPEC_INV,1.0f/k,&j->sp[1],j->me[1],j->data[1]);j->st[fs].pSpecializationInfo=&j->sp[1];}
        if(!ok){free(j);continue;}
        j->ci=ci[i];j->ci.pStages=j->st;
        if(scoped)j->ci.pNext=fc159_input_chain(ci+i);
        j->ci.flags&=~(VkPipelineCreateFlags)VK_PIPELINE_CREATE_DERIVATIVE_BIT;j->ci.basePipelineHandle=VK_NULL_HANDLE;j->ci.basePipelineIndex=-1;
        j->next=next;j->dev=dev;j->cache=cache;j->a=a;j->r=VK_ERROR_UNKNOWN;
        jobs[i]=j;
    }
    /* Avoid a new thread per variant on the automatic path. A caller's
     * externally synchronized pipeline cache and allocation callbacks
     * must never be raced by a second creation. */
    bool wait=!scoped&&!cache&&!a&&getenv("MC7_UW")&&mc7_uw_waiting_thread();
    if(wait)for(uint32_t i=0;i<n;i++)if(jobs[i])jobs[i]->threaded=pthread_create(&jobs[i]->th,NULL,mc7_uw_job_run,jobs[i])==0;
    VkResult r=next(dev,cache,n,ci,a,out);
    for(uint32_t i=0;i<n;i++){
        struct mc7_uw_job *j=jobs[i];
        if(gate[i]&&out[i])mc7_uw_gate_pipe(out[i]);
        if(!j)continue;
        if(j->threaded)pthread_join(j->th,NULL);
        else if(out[i])mc7_uw_job_run(j);
        VkPipeline v=j->out;bool good=j->r==VK_SUCCESS&&v;
        free(j);
        if(!good){if(v){PFN_vkDestroyPipeline d=(PFN_vkDestroyPipeline)vendor_device_proc(dev,"vkDestroyPipeline");if(d)d(dev,v,a);}
            atomic_fetch_add_explicit(&failed,1,memory_order_relaxed);continue;}
        if(!out[i]||!mc7_uw_pair_put(out[i],v)){PFN_vkDestroyPipeline d=(PFN_vkDestroyPipeline)vendor_device_proc(dev,"vkDestroyPipeline");if(d)d(dev,v,a);continue;}
        if(gate[i])mc7_uw_gate_pipe(v);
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
struct mc7_uw_cbs { VkCommandBuffer cb; VkPipeline bound,eff; bool rendering,area,vp_set,vp,gate;
    VkViewport view;
    VkExtent2D target;
};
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
    if(fc160_active())return s->rendering&&s->gate&&s->area&&s->vp_set&&
        s->vp&&fc160_view(s->view,s->target);
    return s->rendering&&s->gate&&(s->vp_set?s->vp:s->area);
}
static void mc7_uw_settle(VkCommandBuffer cb,struct mc7_uw_cbs *s){
    if(!s->bound)return;
    VkPipeline t=mc7_uw_screen(s)?mc7_uw_twin(s->bound):VK_NULL_HANDLE,want=t?t:s->bound;
    if(want==s->eff)return;
    if(t&&fc160_active())atomic_store_explicit(&fc160_bound,true,memory_order_relaxed);
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_uw_bind_next);
    if(b){b(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,want);s->eff=want;}
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_uw_bind_next);if(!b)return;
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS){b(cb,bp,p);return;}
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    if(atomic_load_explicit(&mc7_uw_gate_n,memory_order_relaxed))mc7_uw_gate_seen(p);
    VkPipeline t=mc7_uw_screen(s)?mc7_uw_twin(p):VK_NULL_HANDLE,want=t?t:p;
    if(t&&fc160_active())atomic_store_explicit(&fc160_bound,true,memory_order_relaxed);
    b(cb,bp,want);
    s->bound=p;s->eff=want;
}
static void mc7_uw_begin_common(VkCommandBuffer cb,const VkRenderingInfo *ri){
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    s->rendering=true;   /* (the viewport is dynamic state: it carries over) */
    if(fc160_active()){
        s->area=ri&&!ri->flags&&ri->layerCount==1&&!ri->viewMask&&ri->pDepthAttachment&&
            ri->pDepthAttachment->imageView&&fc159_screen(ri->renderArea);
        if(s->area)s->target=ri->renderArea.extent;
        s->gate=s->area&&fc160_scene();
    }else{
        s->gate=mc7_uw_gate_open();
        s->area=ri&&ri->layerCount<=1&&!ri->viewMask&&mc7_uw_shape((float)ri->renderArea.extent.width,(float)ri->renderArea.extent.height);
    }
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
/* 118.40.118: classic render passes too. FC 27 runs with DM_VK_CLASSIC_RP=1
 * since 118.40.84 (mc7_peanut_gpt.h), and with only the dynamic rendering
 * scopes above no pass counted as rendering: no twin was ever bound. */
static _Atomic(PFN_vkCmdBeginRenderPass) mc7_uw_rp_next;
static _Atomic(PFN_vkCmdBeginRenderPass2) mc7_uw_rp2_next,mc7_uw_rp2khr_next;
static _Atomic(PFN_vkCmdEndRenderPass) mc7_uw_erp_next;
static _Atomic(PFN_vkCmdEndRenderPass2) mc7_uw_erp2_next,mc7_uw_erp2khr_next;
static void mc7_uw_rp_common(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,bool inline_draw){
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    s->rendering=true;
    if(fc160_active()){
        s->area=inline_draw&&bi&&fc159_screen(bi->renderArea)&&mc7_uw_rp_flags(bi->renderPass)==FC160_SCENE_PASS;
        if(s->area)s->target=bi->renderArea.extent;
        s->gate=s->area&&fc160_scene();
    }else{
        s->gate=mc7_uw_gate_open();
        s->area=bi&&mc7_uw_shape((float)bi->renderArea.extent.width,(float)bi->renderArea.extent.height);
    }
    mc7_uw_settle(cb,s);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_rp(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,VkSubpassContents c){
    PFN_vkCmdBeginRenderPass f=atomic_load(&mc7_uw_rp_next);if(!f)return;
    f(cb,bi,c);mc7_uw_rp_common(cb,bi,c==VK_SUBPASS_CONTENTS_INLINE);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_rp2(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,const VkSubpassBeginInfo *sb){
    PFN_vkCmdBeginRenderPass2 f=atomic_load(&mc7_uw_rp2_next);if(!f)return;
    f(cb,bi,sb);mc7_uw_rp_common(cb,bi,sb&&sb->contents==VK_SUBPASS_CONTENTS_INLINE);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_rp2khr(VkCommandBuffer cb,const VkRenderPassBeginInfo *bi,const VkSubpassBeginInfo *sb){
    PFN_vkCmdBeginRenderPass2 f=atomic_load(&mc7_uw_rp2khr_next);if(!f)return;
    f(cb,bi,sb);mc7_uw_rp_common(cb,bi,sb&&sb->contents==VK_SUBPASS_CONTENTS_INLINE);
}
static void mc7_uw_end_common(VkCommandBuffer cb){
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,false);
    if(s){
        s->rendering=false;
        if(fc160_active()){s->gate=false;mc7_uw_settle(cb,s);}
    }
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_erp(VkCommandBuffer cb){
    PFN_vkCmdEndRenderPass f=atomic_load(&mc7_uw_erp_next);if(!f)return;
    f(cb);mc7_uw_end_common(cb);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_erp2(VkCommandBuffer cb,const VkSubpassEndInfo *e){
    PFN_vkCmdEndRenderPass2 f=atomic_load(&mc7_uw_erp2_next);if(!f)return;
    f(cb,e);mc7_uw_end_common(cb);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_erp2khr(VkCommandBuffer cb,const VkSubpassEndInfo *e){
    PFN_vkCmdEndRenderPass2 f=atomic_load(&mc7_uw_erp2khr_next);if(!f)return;
    f(cb,e);mc7_uw_end_common(cb);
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
    if(!n||!v)return;
    if(first!=0&&!fc160_active())return;
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    s->vp_set=true;s->vp=mc7_uw_shape(v[0].width,v[0].height);
    if(fc160_active()){s->view=v[0];s->vp=s->vp&&!first&&n==1;}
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
    if(fc160_active()){
        VkResult r=next(dev,ci,a,out);
        if(r==VK_SUCCESS&&ci&&out)fc160_display(*out,ci->imageExtent);
        return r;
    }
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
    if(fc160_active()){
        UWR("vkCreateImage",fc160_next_image,PFN_vkCreateImage,fc160_image)
        UWR("vkDestroyImage",fc160_next_destroy,PFN_vkDestroyImage,fc160_destroy)
        UWR("vkQueueSignalReleaseImageANDROID",fc160_next_release,fc160_release_fn,fc160_release)
        UWR("vkQueuePresentKHR",fc160_next_present,PFN_vkQueuePresentKHR,fc160_present)
    }
    UWR("vkCreateGraphicsPipelines",mc7_uw_pipes_next,PFN_vkCreateGraphicsPipelines,mc7_uw_pipelines)
    UWR("vkCreateSwapchainKHR",mc7_uw_swap_next,PFN_vkCreateSwapchainKHR,mc7_uw_swapchain)
    UWR("vkCmdBindPipeline",mc7_uw_bind_next,PFN_vkCmdBindPipeline,mc7_uw_bind)
    UWR("vkCmdBeginRendering",mc7_uw_begin_next,PFN_vkCmdBeginRendering,mc7_uw_begin)
    UWR("vkCmdBeginRenderingKHR",mc7_uw_beginkhr_next,PFN_vkCmdBeginRendering,mc7_uw_beginkhr)
    UWR("vkCmdEndRendering",mc7_uw_end_next,PFN_vkCmdEndRendering,mc7_uw_end)
    UWR("vkCmdEndRenderingKHR",mc7_uw_endkhr_next,PFN_vkCmdEndRendering,mc7_uw_endkhr)
    UWR("vkCreateRenderPass",mc7_uw_crp_next,PFN_vkCreateRenderPass,mc7_uw_crp)
    UWR("vkCreateRenderPass2",mc7_uw_crp2_next,PFN_vkCreateRenderPass2,mc7_uw_crp2)
    UWR("vkCreateRenderPass2KHR",mc7_uw_crp2khr_next,PFN_vkCreateRenderPass2,mc7_uw_crp2khr)
    UWR("vkDestroyRenderPass",mc7_uw_drp_next,PFN_vkDestroyRenderPass,mc7_uw_drp)
    UWR("vkCmdBeginRenderPass",mc7_uw_rp_next,PFN_vkCmdBeginRenderPass,mc7_uw_rp)
    UWR("vkCmdBeginRenderPass2",mc7_uw_rp2_next,PFN_vkCmdBeginRenderPass2,mc7_uw_rp2)
    UWR("vkCmdBeginRenderPass2KHR",mc7_uw_rp2khr_next,PFN_vkCmdBeginRenderPass2,mc7_uw_rp2khr)
    UWR("vkCmdEndRenderPass",mc7_uw_erp_next,PFN_vkCmdEndRenderPass,mc7_uw_erp)
    UWR("vkCmdEndRenderPass2",mc7_uw_erp2_next,PFN_vkCmdEndRenderPass2,mc7_uw_erp2)
    UWR("vkCmdEndRenderPass2KHR",mc7_uw_erp2khr_next,PFN_vkCmdEndRenderPass2,mc7_uw_erp2khr)
    UWR("vkCmdSetViewport",mc7_uw_vp_next,PFN_vkCmdSetViewport,mc7_uw_set_vp)
    UWR("vkCmdSetViewportWithCount",mc7_uw_vpc_next,PFN_vkCmdSetViewportWithCount,mc7_uw_set_vpc)
    UWR("vkCmdSetViewportWithCountEXT",mc7_uw_vpcext_next,PFN_vkCmdSetViewportWithCount,mc7_uw_set_vpcext)
    UWR("vkBeginCommandBuffer",mc7_uw_cbbegin_next,PFN_vkBeginCommandBuffer,mc7_uw_cbbegin)
    UWR("vkDestroyPipeline",mc7_uw_destroy_next,PFN_vkDestroyPipeline,mc7_uw_destroy)
#undef UWR
    return f;
}
