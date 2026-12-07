/* SPDX-License-Identifier: GPL-3.0-or-later
 * P42 ultrawide (118.40.78: a test copy; 118.40.79: in the one build, on by
 * default for FC 27 and DRAGON BALL Sparking! ZERO; 118.40.86 separates
 * FC 27's depthless pulled overlays and keeps offscreen shadow targets native.
 * MC7_UW=0/1 for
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

enum { MC7_UW_SPEC=19779, MC7_UW_MODS=32768, MC7_UW_PAIRS=16384 };
#ifndef MC7_DRAW_TIME_H   /* (the crowd counters live in mc7_draw_time.h; the unit test has neither) */
static _Thread_local bool mc7_dt_crowd;
static atomic_bool mc7_dt_crowd_seen;
#endif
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
/* 118.40.86: preserve original HUD unless explicitly requested. */
static int mc7_uw_ui_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(mc7_uw_on()<=0)return 0;
    const char *e=getenv("MC7_UW_UI");
    v=e?strcmp(e,"0")!=0:0;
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
/* *cls 1 = projected with vertex inputs, 2 = flat, 4 = projected pulled vertices.
 * Class 4 is still valid 3D; classify possible overlays at pipeline creation. */
static bool mc7_uw_keep_any_edge(int kind,bool inputs,bool fc_title){
    /* Do not bend FC27 perspective primitives at the old 16:9 boundary.
     * Orthographic w=1 layers still retain the fullscreen edge guard. */
    return kind==2||(kind==1&&!inputs&&!fc_title);
}
/* P40.90: the captured FC27 R8 comparison-mask vertex programs emit
 * orthographic positions (w=1), not HUD. Opt in only by exact module hash;
 * the pipeline policy below also requires their captured fragment and format.
 * Class 6 is intentionally excluded from general 2D/UI squeezing. */
static bool mc7_uw_mask_vertex(uint64_t h){
    return h==0x0f6080bc4731ec13ull||h==0xd03a44e8d1de4592ull;
}
static bool mc7_uw_mask_on(void){
    const char *e=getenv("MC7_UW_SHADOW_MASK");return !e||strcmp(e,"0")!=0;
}
static uint32_t *mc7_uw_vs(const uint32_t *w,size_t nw,size_t *out_n,int *cls,bool mask){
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
    /* 118.40.83: 2D without vertex attributes too (FC 27 builds quads in its
     * R8 masks from buffers, bc57a4977026ee3b): full-screen triangles keep
     * their place by the edge rule */
    int kind=(mask||w_calc)?1:mc7_uw_ui_on()>0?2:0;
    /* 118.40.81: a projected shader without vertex attributes pulls its
     * vertices from buffers: FC 27's UI (menus, the scene composited into
     * them, the player marker). Its edges stay for any w: 118.40.80 kept
     * them only for w = 1 and the menus kept bars at the sides. */
    bool edge_any=!mask&&mc7_uw_keep_any_edge(kind,inputs,p1_title("/0100C49025D3E000"));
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
    v.w[3]=next;out=v.w;*out_n=v.n;*cls=mask?6:kind==1&&!inputs?4:kind;
done:
    free(loc);free(sc);free(cst);free(pc);free(vsz);free(ptr_pointee);free(ptr_sc);free(var_ptr);free(def);free(cval);free(ty);
    return out;
}
/* ---------- modules that carry the constant, and their kind ---------- */
static VkShaderModule mc7_uw_mods[MC7_UW_MODS];
static uint8_t mc7_uw_mod_cls[MC7_UW_MODS];
static uint64_t mc7_uw_mod_hash[MC7_UW_MODS];   /* the host's module hash, for the logs */
static pthread_mutex_t mc7_uw_mu=PTHREAD_MUTEX_INITIALIZER;
static unsigned mc7_uw_hash(uint64_t h,unsigned size){return (unsigned)((h*0x9e3779b97f4a7c15ull)>>40)&(size-1);}
static void mc7_uw_remember(VkShaderModule m,int cls,uint64_t hash){
    if(!m||cls<=0)return;
    pthread_mutex_lock(&mc7_uw_mu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)m,MC7_UW_MODS);
    for(unsigned i=0;i<MC7_UW_MODS;i++,h=(h+1)&(MC7_UW_MODS-1))
        if(!mc7_uw_mods[h]||mc7_uw_mods[h]==m){mc7_uw_mods[h]=m;mc7_uw_mod_cls[h]=(uint8_t)cls;mc7_uw_mod_hash[h]=hash;break;}
    pthread_mutex_unlock(&mc7_uw_mu);
}
static int mc7_uw_class_hash(VkShaderModule m,uint64_t *hash){
    if(hash)*hash=0;
    if(!m)return 0;
    int r=0;pthread_mutex_lock(&mc7_uw_mu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)m,MC7_UW_MODS);
    for(unsigned i=0;i<MC7_UW_MODS;i++,h=(h+1)&(MC7_UW_MODS-1)){if(!mc7_uw_mods[h])break;if(mc7_uw_mods[h]==m){r=mc7_uw_mod_cls[h];if(hash)*hash=mc7_uw_mod_hash[h];break;}}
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
            unsigned j=h;mc7_uw_mods[j]=VK_NULL_HANDLE;mc7_uw_mod_cls[j]=0;mc7_uw_mod_hash[j]=0;
            for(unsigned s=(j+1)&(MC7_UW_MODS-1);mc7_uw_mods[s];s=(s+1)&(MC7_UW_MODS-1)){
                unsigned home=mc7_uw_hash((uint64_t)(uintptr_t)mc7_uw_mods[s],MC7_UW_MODS);
                if(((s-home)&(MC7_UW_MODS-1))>=((s-j)&(MC7_UW_MODS-1))){
                    mc7_uw_mods[j]=mc7_uw_mods[s];mc7_uw_mod_cls[j]=mc7_uw_mod_cls[s];mc7_uw_mod_hash[j]=mc7_uw_mod_hash[s];
                    mc7_uw_mods[s]=VK_NULL_HANDLE;mc7_uw_mod_cls[s]=0;mc7_uw_mod_hash[s]=0;j=s;}
            }
            break;
        }
    }
    pthread_mutex_unlock(&mc7_uw_mu);
}
/* ---------- 2D pipelines and their squeezed twins ---------- */
static VkPipeline mc7_uw_pk[MC7_UW_PAIRS],mc7_uw_pv[MC7_UW_PAIRS];
static uint64_t mc7_uw_pvs[MC7_UW_PAIRS],mc7_uw_pfs[MC7_UW_PAIRS];   /* its shaders' hashes, for the logs */
static atomic_uint mc7_uw_npairs;
static pthread_mutex_t mc7_uw_pmu=PTHREAD_MUTEX_INITIALIZER;
static bool mc7_uw_pair_put(VkPipeline p,VkPipeline v,uint64_t vsh,uint64_t fsh){
    bool ok=false;pthread_mutex_lock(&mc7_uw_pmu);
    if(atomic_load(&mc7_uw_npairs)<MC7_UW_PAIRS*3/4){
        unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)p,MC7_UW_PAIRS);
        for(unsigned i=0;i<MC7_UW_PAIRS;i++,h=(h+1)&(MC7_UW_PAIRS-1))
            if(!mc7_uw_pk[h]||mc7_uw_pk[h]==p){if(!mc7_uw_pk[h])atomic_fetch_add(&mc7_uw_npairs,1);
                mc7_uw_pk[h]=p;mc7_uw_pv[h]=v;mc7_uw_pvs[h]=vsh;mc7_uw_pfs[h]=fsh;ok=true;break;}
    }
    pthread_mutex_unlock(&mc7_uw_pmu);return ok;
}
static VkPipeline mc7_uw_twin_h(VkPipeline p,uint64_t *vsh,uint64_t *fsh){
    if(!p||!atomic_load_explicit(&mc7_uw_npairs,memory_order_relaxed))return VK_NULL_HANDLE;
    VkPipeline r=VK_NULL_HANDLE;pthread_mutex_lock(&mc7_uw_pmu);
    unsigned h=mc7_uw_hash((uint64_t)(uintptr_t)p,MC7_UW_PAIRS);
    for(unsigned i=0;i<MC7_UW_PAIRS;i++,h=(h+1)&(MC7_UW_PAIRS-1)){if(!mc7_uw_pk[h])break;
        if(mc7_uw_pk[h]==p){r=mc7_uw_pv[h];if(vsh)*vsh=mc7_uw_pvs[h];if(fsh)*fsh=mc7_uw_pfs[h];break;}}
    pthread_mutex_unlock(&mc7_uw_pmu);return r;
}
static VkPipeline mc7_uw_twin(VkPipeline p){return mc7_uw_twin_h(p,NULL,NULL);}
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
                    mc7_uw_pk[j]=mc7_uw_pk[s];mc7_uw_pv[j]=mc7_uw_pv[s];mc7_uw_pvs[j]=mc7_uw_pvs[s];mc7_uw_pfs[j]=mc7_uw_pfs[s];
                    mc7_uw_pk[s]=VK_NULL_HANDLE;mc7_uw_pv[s]=VK_NULL_HANDLE;j=s;}
            }
            break;
        }
    }
    pthread_mutex_unlock(&mc7_uw_pmu);return r;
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
/* P40.92: FC27 forward material screen-space two-channel lighting reads.
 * Verified original captured modules use FragCoord.x / render width, then
 * scale by material UBO [0][200][2] for a specific texture sample. The
 * sampled channels are combined with other lighting terms. Unlike the
 * light-space R8 atlas, a screen-space texture can retain native projection.
 * Candidate: use the camera's forward horizontal factor k for this sample, about the screen centre,
 * before its existing uniform scale. Do NOT change other FragCoord users
 * (pixel-addressed depth, tile indices, etc.). Exact hash is checked by caller.
 * Specialization 1 is the original finite-coordinate result.
 */
struct mc7_uw_uv_target { uint32_t mul,div,scale; };
static struct mc7_uw_uv_target mc7_uw_fc_uv_target(uint64_t h){
    switch(h){
    case 0x0e364990d6ba197eull:return (struct mc7_uw_uv_target){1705,1687,1704};
    case 0x3601c464fe619678ull:return (struct mc7_uw_uv_target){2210,2177,2209};
    case 0x618079a72c8cf1d2ull:return (struct mc7_uw_uv_target){2411,2337,2410};
    case 0x6661d096b34213e0ull:return (struct mc7_uw_uv_target){1860,1774,1859};
    case 0x84346bce3f725f6dull:return (struct mc7_uw_uv_target){5573,5393,5572};
    case 0x95a95d7d12b39ec4ull:return (struct mc7_uw_uv_target){6555,6285,6554};
    case 0xa714e7046e791aebull:return (struct mc7_uw_uv_target){8412,8351,8411};
    case 0xb68b587ba5ed308cull:return (struct mc7_uw_uv_target){6736,6730,6735};
    case 0xb9e12d75cc9d2818ull:return (struct mc7_uw_uv_target){3336,3167,3335};
    case 0xbb56030b9c6bd318ull:return (struct mc7_uw_uv_target){4280,4262,4279};
    case 0xd6aca6dedb23cbacull:return (struct mc7_uw_uv_target){7468,7193,7467};
    case 0xf7af51924850207bull:return (struct mc7_uw_uv_target){5184,5124,5183};
    default:return (struct mc7_uw_uv_target){0};
    }
}
enum { MC7_UW_CLASS_CAMERA_UV=7 };
static float mc7_uw_fragment_factor(int cls,float k){
    return cls==MC7_UW_CLASS_CAMERA_UV?k:1.0f/k;
}
static bool mc7_uw_fc_uv_on(void){
    const char *e=getenv("MC7_UW_SHADOW_UV");return !e||strcmp(e,"0")!=0;
}
static uint32_t *mc7_uw_fc_uv(const uint32_t *w,size_t nw,size_t *out_n,unsigned *count,struct mc7_uw_uv_target target){
    *count=0;if(!w||nw<6||w[0]!=0x07230203u||!target.mul||!target.div||!target.scale||
        w[3]>=(1u<<22)||target.mul>=w[3]||target.div>=w[3]||target.scale>=w[3])return NULL;
    uint32_t tf=0;size_t decl=0,fn=0,at=0,div_at=0;bool frag=false;
    for(size_t i=5;i<nw;){
        uint32_t op=w[i]&65535u,n=w[i]>>16;const uint32_t *a=w+i+1;
        if(!n||n>nw-i)return NULL;
        if(op==15&&n>=3&&a[0]==4)frag=true;
        if(op==22&&n==3&&a[1]==32&&!tf)tf=a[0];
        if(op==71&&n==4&&a[1]==1&&a[2]==MC7_UW_SPEC_INV)return NULL;
        if(!decl&&((op>=19&&op<=39)||(op>=41&&op<=52)||op==59))decl=i;
        if(op==54&&!fn)fn=i;
        if(op==136&&n==5&&a[0]==tf&&a[1]==target.div)div_at=i;
        if(op==133&&n==5&&a[0]==tf&&a[1]==target.mul&&a[2]==target.div&&a[3]==target.scale)at=i;
        i+=n;
    }
    if(!frag||!tf||!decl||!fn||!div_at||!at||div_at>=at)return NULL;
    uint32_t spec=w[3],half=spec+1,one=spec+2,delta=spec+3,inv_delta=spec+4,shift=spec+5,mapped=spec+6;
    mc7_uw_vec v={0};for(size_t i=0;i<5;i++)mc7_uw_push(&v,w[i]);
    for(size_t i=5;i<nw;){
        uint32_t n=w[i]>>16;const uint32_t *a=w+i+1;
        if(i==decl){uint32_t o[3]={spec,1,MC7_UW_SPEC_INV};mc7_uw_ins(&v,71,o,3);}
        if(i==fn){
            uint32_t s[3]={tf,spec,0x3f800000u},h[3]={tf,half,0x3f000000u},o[3]={tf,one,0x3f800000u};
            mc7_uw_ins(&v,50,s,3);mc7_uw_ins(&v,43,h,3);mc7_uw_ins(&v,43,o,3);
        }
        if(i==at){
            uint32_t d[4]={tf,delta,target.div,half},m[4]={tf,inv_delta,spec,one};
            uint32_t s[4]={tf,shift,delta,inv_delta},r[4]={tf,mapped,target.div,shift};
            mc7_uw_ins(&v,131,d,4);mc7_uw_ins(&v,131,m,4);mc7_uw_ins(&v,133,s,4);mc7_uw_ins(&v,129,r,4);
        }
        mc7_uw_push(&v,w[i]);for(unsigned j=0;j<n-1;j++)mc7_uw_push(&v,i==at&&j==2?mapped:a[j]);
        i+=n;
    }
    if(v.oom){free(v.w);return NULL;}v.w[3]=mapped+1;*out_n=v.n;*count=1;return v.w;
}
static uint32_t *mc7_uw_fs(const uint32_t *w,size_t nw,size_t *out_n,unsigned *count){
    *count=0;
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
    if(!t_float||!first_fn||!first_decl||spec_used)goto done;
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
                    if(b<bound&&fcv[b]){if(ptr==b){fvec[r]=1;x=TX;}else if(fcp[ptr]==1)x=TX;else x=TS;}
                    else if(b<bound){x=vt[b];if(sc[b]==2)x|=TS;}}
                else if(op==81&&len>=4&&a[2]<bound){if(fvec[a[2]])x=len>=5&&a[3]==0?TX:TS;else x=t[a[2]];}
                else if(op>=87&&op<=98)x=TS;
                else for(unsigned j=2;j<len-1;j++)if(a[j]<bound)x|=t[a[j]];
                if((t[r]|x)!=t[r]){t[r]|=x;ch=true;}
            }
            i+=len;
        }
        if(!ch)break;
    }
    /* Reuse repl as temporary flags for scalar 2*x (only x-tainted). */
    for(size_t i=first_fn;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(op==133&&len==5&&a[0]==t_float&&a[1]<bound&&a[2]<bound&&a[3]<bound){
            for(unsigned q=2;q<=3;q++)if(cst[a[q]]&&cty[a[q]]==t_float&&cval[a[q]]==0x40000000u&&t[a[5-q]]==TX)repl[a[1]]=1;
        }
        i+=len;
    }
    /* Candidates: fma(x,2,-1), or split 2*x-1 / 2*x+(-1). */
    unsigned nc=0;
    for(size_t i=first_fn;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(glsl&&op==12&&len==8&&a[0]==t_float&&a[2]==glsl&&a[3]==50&&a[1]<bound&&a[4]<bound&&a[5]<bound&&a[6]<bound&&
           (t[a[4]]&TX)&&!(t[a[4]]&TS)&&cst[a[5]]&&cval[a[5]]==0x40000000u&&cty[a[5]]==t_float&&
           cst[a[6]]&&cval[a[6]]==0xbf800000u&&cty[a[6]]==t_float){cand[a[1]]=1;nc++;}
        else if(p1_title("/0100C49025D3E000")&&(op==129||op==131)&&len==5&&a[0]==t_float&&a[1]<bound&&a[2]<bound&&a[3]<bound){
            bool match=repl[a[2]]&&cst[a[3]]&&cty[a[3]]==t_float&&cval[a[3]]==(op==131?0x3f800000u:0xbf800000u);
            if(op==129)match|=repl[a[3]]&&cst[a[2]]&&cty[a[2]]==t_float&&cval[a[2]]==0xbf800000u;
            if(match){cand[a[1]]=1;nc++;}
        }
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
    memset(repl,0,bound*sizeof(*repl));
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
        if(i>=first_fn&&(op==12||op==129||op==131)&&len>=3&&a[1]<bound&&cand[a[1]]){uint32_t o[4]={t_float,repl[a[1]],a[1],kinv};mc7_uw_ins(&v,133,o,4);}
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
static bool mc7_uw_gate_seen(VkPipeline p){
    unsigned n=atomic_load_explicit(&mc7_uw_gate_n,memory_order_relaxed);if(n>64)n=64;
    for(unsigned i=0;i<n;i++)if(atomic_load_explicit(&mc7_uw_gate_pipes[i],memory_order_relaxed)==p){
        int64_t now=mc7_uw_now(),old=atomic_exchange(&mc7_uw_gate_ns,now);
        if(now-old>45000000000ll)LOGI("P42 ultrawide: a match is on screen, twins bound");
        atomic_store_explicit(&mc7_dt_crowd_seen,true,memory_order_relaxed);
        return true;}
    return false;
}
static bool mc7_uw_gate_open(void){
    if(mc7_uw_gate_on()<=0)return true;
    int64_t last=atomic_load_explicit(&mc7_uw_gate_ns,memory_order_relaxed);
    return last&&mc7_uw_now()-last<45000000000ll;   /* 118.40.83: 10 s turned it off in matches */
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
    VkPipeline out; VkResult r; pthread_t th; bool threaded,want; uint64_t vsh,fsh;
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
/* ---------- FC 27: the crowd's second blend source ----------
 * 118.40.84: the host's shader pack lacks the dual-source module of some of
 * FC 27's crowd pixel shaders (host log: "a SRC1 blend factor with no
 * dual-source module ... the second source reads as zero"). The host then
 * creates the pipeline with ONE_MINUS_SRC1_COLOR made ONE: the crowd's
 * coverage is lost and the people vanish from the stands. A pipeline with
 * exactly that result (one colour target; colour ONE + ONE, alpha ONE +
 * ONE_MINUS_SRC_ALPHA, both ADD; 118.40.52 read the crowd's real blend as
 * colour ONE + ONE_MINUS_SRC1_COLOR, alpha ONE + ONE_MINUS_SRC_ALPHA) and a
 * pixel shader whose only outputs are locations 0 and 1 gets that shader with
 * output 1 as the second source of location 0 (Index 1) and colour ONE +
 * ONE_MINUS_SRC1_COLOR. MC7_FC_DUAL2=0 turns it off. */
struct mc7_dual_mod { VkShaderModule m,dual; uint32_t *w; size_t n; };
static struct mc7_dual_mod mc7_dual_mods[512];
static unsigned mc7_dual_n;static size_t mc7_dual_bytes;
static pthread_mutex_t mc7_dual_mu=PTHREAD_MUTEX_INITIALIZER;
static int mc7_dual_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0; /* independent of projection policy */
    const char *e=getenv("MC7_FC_DUAL2");
    if(!e&&!getenv("DM_TEMP"))return 0;
    v=e?strcmp(e,"0")!=0:p1_title("/0100C49025D3E000");
    atomic_store(&on,v);
    LOGI("P42 FC 27 crowd blend with its second source restored where the host zeroed it: %s (MC7_FC_DUAL2=0/1)",v?"on":"off");
    return v;
}
/* a pixel shader whose outputs are exactly locations 0 and 1, with no Index */
static bool mc7_dual_candidate(const uint32_t *w,size_t nw){
    if(!w||nw<6||w[0]!=0x07230203u)return false;
    uint32_t bound=w[3];if(!bound||bound>(1u<<22))return false;
    bool frag=false;unsigned outs=0,mask=0;
    uint32_t *loc=calloc(bound,4);uint8_t *idx=calloc(bound,1);
    if(!loc||!idx){free(loc);free(idx);return false;}
    for(uint32_t i=0;i<bound;i++)loc[i]=~0u;
    for(size_t i=5;i<nw;){uint32_t op=w[i]&0xffffu,len=w[i]>>16;if(!len||i+len>nw)break;const uint32_t *a=w+i+1;
        if(op==15&&len>=3&&a[0]==4)frag=true;
        if(op==71&&len>=4&&a[0]<bound){if(a[1]==30)loc[a[0]]=a[2];if(a[1]==32)idx[a[0]]=1;}
        if(op==59&&len>=4&&a[2]==3&&a[1]<bound&&loc[a[1]]!=~0u){outs++;if(loc[a[1]]<32)mask|=1u<<loc[a[1]];if(idx[a[1]])mask|=1u<<31;}
        if(op==54)break;
        i+=len;}
    free(loc);free(idx);
    return frag&&outs==2&&mask==3u;
}
static void mc7_dual_note(VkShaderModule m,const uint32_t *w,size_t nw){
    if(!m||mc7_dual_on()<=0||!mc7_dual_candidate(w,nw))return;
    uint32_t *c=malloc(nw*4);if(!c)return;memcpy(c,w,nw*4);
    pthread_mutex_lock(&mc7_dual_mu);
    if(mc7_dual_n<512&&mc7_dual_bytes+nw*4<(24u<<20)){mc7_dual_mods[mc7_dual_n++]=(struct mc7_dual_mod){m,VK_NULL_HANDLE,c,nw};mc7_dual_bytes+=nw*4;c=NULL;}
    pthread_mutex_unlock(&mc7_dual_mu);
    free(c);
}
static void mc7_dual_forget(VkDevice dev,VkShaderModule m){
    if(!m||!atomic_load_explicit((atomic_uint *)&mc7_dual_n,memory_order_relaxed))return;
    VkShaderModule d=VK_NULL_HANDLE;uint32_t *w=NULL;
    pthread_mutex_lock(&mc7_dual_mu);
    for(unsigned i=0;i<mc7_dual_n;i++)if(mc7_dual_mods[i].m==m){d=mc7_dual_mods[i].dual;w=mc7_dual_mods[i].w;mc7_dual_bytes-=mc7_dual_mods[i].n*4;
        mc7_dual_mods[i]=mc7_dual_mods[--mc7_dual_n];break;}
    pthread_mutex_unlock(&mc7_dual_mu);
    free(w);
    if(d&&dev){PFN_vkDestroyShaderModule f=(PFN_vkDestroyShaderModule)vendor_device_proc(dev,"vkDestroyShaderModule");if(f)f(dev,d,NULL);}
}
/* output 1 as the second source of location 0 */
static uint32_t *mc7_dual_patch(const uint32_t *w,size_t nw,size_t *on){
    uint32_t bound=w[3];uint32_t var=0;
    uint8_t *out=calloc(bound,1);if(!out)return NULL;
    for(size_t i=5;i<nw;){uint32_t op=w[i]&0xffffu,len=w[i]>>16;if(!len||i+len>nw)break;const uint32_t *a=w+i+1;
        if(op==59&&len>=4&&a[2]==3&&a[1]<bound)out[a[1]]=1;
        if(op==54)break;
        i+=len;}
    for(size_t i=5;i<nw&&!var;){uint32_t op=w[i]&0xffffu,len=w[i]>>16;if(!len||i+len>nw)break;const uint32_t *a=w+i+1;
        if(op==71&&len==4&&a[1]==30&&a[2]==1&&a[0]<bound&&out[a[0]])var=a[0];
        if(op==54)break;
        i+=len;}
    free(out);
    if(!var)return NULL;
    uint32_t *r=malloc((nw+4)*4);if(!r)return NULL;
    size_t k=0;
    for(size_t i=0;i<5;i++)r[k++]=w[i];
    for(size_t i=5;i<nw;){uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        for(uint32_t q=0;q<len;q++)r[k++]=w[i+q];
        if(op==71&&len==4&&a[0]==var&&a[1]==30&&a[2]==1){r[k-1]=0;r[k++]=(4u<<16)|71u;r[k++]=var;r[k++]=32u;r[k++]=1u;}   /* Location 0, Index 1 */
        i+=len;}
    *on=k;return r;
}
/* 118.40.88: the eight captured single-output crowd fragment shaders all
 * have OpKill and write alpha=1. The missing second source cannot be
 * recreated from output 1 (there is none). For exactly these VS/FS pairs
 * and the host's additive fallback, test opaque surviving-fragment coverage.
 * Do not alter genuine dual-source pipelines, other materials or MRTs. */
static bool mc7_fc_crowd_pair(uint64_t v,uint64_t f){
    if(v!=0xe38404aa6d2bcaa9ull)return false;
    switch(f){
    case 0x0e09992859d1573cull:case 0x0e40da1078179216ull:
    case 0x34857ba1e58b77c8ull:case 0x37075d2a14a772dbull:
    case 0x4088d2f8edf9f467ull:case 0x90daf300beea7ec5ull:
    case 0xc1c7809c10ec4096ull:case 0xc4cd9a8fe13ecb06ull:return true;
    default:return false;
    }
}
static bool mc7_fc_crowd_blend(const VkPipelineColorBlendAttachmentState *x){
    return x&&x->blendEnable&&x->srcColorBlendFactor==VK_BLEND_FACTOR_ONE&&x->dstColorBlendFactor==VK_BLEND_FACTOR_ONE&&x->colorBlendOp==VK_BLEND_OP_ADD&&
        x->srcAlphaBlendFactor==VK_BLEND_FACTOR_ONE&&x->dstAlphaBlendFactor==VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA&&x->alphaBlendOp==VK_BLEND_OP_ADD;
}
static bool mc7_fc_crowd_format(const VkPipelineRenderingCreateInfo *ri){
    return ri&&ri->colorAttachmentCount==1&&ri->pColorAttachmentFormats&&ri->pColorAttachmentFormats[0]==VK_FORMAT_B10G11R11_UFLOAT_PACK32&&ri->depthAttachmentFormat==VK_FORMAT_D32_SFLOAT;
}
/* the pipeline's pixel stage turned dual-source if it is the zeroed crowd blend; true when ci was copied into *t */
static bool mc7_dual_fix(VkDevice dev,const VkGraphicsPipelineCreateInfo *ci,VkGraphicsPipelineCreateInfo *t,
                         VkPipelineShaderStageCreateInfo *st,VkPipelineColorBlendStateCreateInfo *cb,VkPipelineColorBlendAttachmentState *att){
    if(!ci->pStages||ci->stageCount>8)return false;
    const VkPipelineColorBlendStateCreateInfo *b=ci->pColorBlendState;
    if(!b||b->attachmentCount!=1||!b->pAttachments)return false;
    const VkPipelineColorBlendAttachmentState *x=&b->pAttachments[0];
    int fs=-1,vs=-1;for(uint32_t s=0;s<ci->stageCount;s++){
        if(ci->pStages[s].stage==VK_SHADER_STAGE_FRAGMENT_BIT)fs=(int)s;
        if(ci->pStages[s].stage==VK_SHADER_STAGE_VERTEX_BIT)vs=(int)s;
    }
    if(fs<0)return false;
    uint64_t vh=0,fh=0;
    if(vs>=0)mc7_uw_class_hash(ci->pStages[vs].module,&vh);
    mc7_uw_class_hash(ci->pStages[fs].module,&fh);
    if(p1_title("/0100C49025D3E000")&&mc7_fc_crowd_pair(vh,fh)){
        const char *opt=getenv("MC7_FC_CROWD_COVERAGE");
        const VkPipelineRenderingCreateInfo *ri=NULL;
        for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci->pNext;p;p=p->pNext)if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)ri=(const VkPipelineRenderingCreateInfo *)p;
        bool dynamic=false;const VkPipelineDynamicStateCreateInfo *dy=ci->pDynamicState;
        if(dy&&dy->pDynamicStates)for(uint32_t q=0;q<dy->dynamicStateCount;q++)if(dy->pDynamicStates[q]==VK_DYNAMIC_STATE_COLOR_BLEND_ENABLE_EXT||dy->pDynamicStates[q]==VK_DYNAMIC_STATE_COLOR_BLEND_EQUATION_EXT)dynamic=true;
        bool repair=(!opt||strcmp(opt,"0"))&&!dynamic&&mc7_fc_crowd_format(ri)&&mc7_fc_crowd_blend(x);
        static atomic_uint seen;unsigned n=atomic_fetch_add(&seen,1)+1;
        if(n<=64)LOGI("P42 FC27 crowd single-output %016llx: blend %d/%d alpha %d/%d dynamic %d coverage %s",(unsigned long long)fh,x->srcColorBlendFactor,x->dstColorBlendFactor,x->srcAlphaBlendFactor,x->dstAlphaBlendFactor,dynamic,repair?"opaque surviving fragments":"unchanged");
        if(repair){*t=*ci;*cb=*b;*att=*x;att->dstColorBlendFactor=VK_BLEND_FACTOR_ZERO;cb->pAttachments=att;t->pColorBlendState=cb;return true;}
    }
    if(!mc7_fc_crowd_blend(x)||!atomic_load_explicit((atomic_uint *)&mc7_dual_n,memory_order_relaxed))return false;
    VkShaderModule m=ci->pStages[fs].module,d=VK_NULL_HANDLE;
    pthread_mutex_lock(&mc7_dual_mu);
    int at=-1;for(unsigned i=0;i<mc7_dual_n;i++)if(mc7_dual_mods[i].m==m){at=(int)i;d=mc7_dual_mods[i].dual;break;}
    if(at>=0&&!d){
        size_t on=0;uint32_t *pw=mc7_dual_patch(mc7_dual_mods[at].w,mc7_dual_mods[at].n,&on);
        PFN_vkCreateShaderModule cm=(PFN_vkCreateShaderModule)vendor_device_proc(dev,"vkCreateShaderModule");
        if(pw&&cm){VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=on*4,.pCode=pw};
            if(cm(dev,&mi,NULL,&d)!=VK_SUCCESS)d=VK_NULL_HANDLE;}
        free(pw);
        mc7_dual_mods[at].dual=d;
        if(d){static atomic_uint nd;unsigned q=atomic_fetch_add(&nd,1)+1;if(q<=16)LOGI("P42 FC 27 crowd: a pixel shader made dual-source (%u)",q);}
    }
    pthread_mutex_unlock(&mc7_dual_mu);
    if(!d)return false;
    *t=*ci;memcpy(st,ci->pStages,ci->stageCount*sizeof(*st));st[fs].module=d;t->pStages=st;
    *cb=*b;*att=*x;att->dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;cb->pAttachments=att;t->pColorBlendState=cb;
    return true;
}
/* FC27: a depthless pulled draw is a candidate overlay, not proven geometry.
 * Preserve its native coordinates unless explicitly opting in. Depth-writing
 * pulled geometry remains eligible; fragment reconstruction is independent. */
static bool mc7_uw_native_overlay(int vc,bool fc_title,bool depth_write,bool depth_test,bool blended){
    const char *e=getenv("MC7_UW_PULL_OVERLAY");
    return fc_title&&vc==4&&(!e||strcmp(e,"1"))&&!depth_write&&(!depth_test||blended);
}
static bool mc7_uw_shadow_target(const VkPipelineRenderingCreateInfo *ri,const VkPipelineRasterizationStateCreateInfo *rs){
    if(!ri)return false;
    if(ri->depthAttachmentFormat==VK_FORMAT_D16_UNORM||ri->depthAttachmentFormat==VK_FORMAT_D16_UNORM_S8_UINT)return true;
    return ri->colorAttachmentCount==0&&ri->depthAttachmentFormat!=VK_FORMAT_UNDEFINED&&rs&&rs->depthBiasEnable;
}
/* P40.89: a known screen-space reconstruction FS is not a shadow caster.
 * For a colour-producing pass, retain the original VS on D16 and apply
 * inverse NDC only when the existing screen-area/viewport policy selects it.
 * Unknown shaders and true depth-only shadow maps retain the old policy. */
static bool mc7_uw_shadow_reconstruct(uint64_t fh,int fc,bool fc_title,const VkPipelineRenderingCreateInfo *ri){
    return fc_title&&fc==3&&mc7_uw_fc_ndc_id(fh)!=0&&ri&&ri->colorAttachmentCount>0&&ri->pColorAttachmentFormats;
}
static bool mc7_uw_mask_pair(uint64_t vh,uint64_t fh,int vc,bool fc_title,const VkPipelineRenderingCreateInfo *ri){
    return fc_title&&vc==6&&mc7_uw_mask_vertex(vh)&&fh==0x9d6361aacc5ba0ccull&&ri&&
        ri->colorAttachmentCount==1&&ri->pColorAttachmentFormats&&ri->pColorAttachmentFormats[0]==VK_FORMAT_R8_UNORM&&
        ri->depthAttachmentFormat==VK_FORMAT_UNDEFINED&&ri->stencilAttachmentFormat==VK_FORMAT_UNDEFINED&&ri->viewMask==0;
}
static VKAPI_ATTR VkResult VKAPI_CALL mc7_uw_pipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *out){
    PFN_vkCreateGraphicsPipelines next=atomic_load(&mc7_uw_pipes_next);
    if(!next)return VK_ERROR_INITIALIZATION_FAILED;
    if(!ci||!n||n>16||!out)return next(dev,cache,n,ci,a,out);
    /* 118.40.84: the crowd's second blend source first (above) */
    VkGraphicsPipelineCreateInfo dci[16];VkPipelineShaderStageCreateInfo dst_[16][8];VkPipelineColorBlendStateCreateInfo dcb[16];VkPipelineColorBlendAttachmentState datt[16];
    bool dany=false;
    if(mc7_dual_on()>0)for(uint32_t i=0;i<n;i++){dci[i]=ci[i];if(mc7_dual_fix(dev,&ci[i],&dci[i],dst_[i],&dcb[i],&datt[i]))dany=true;}
    if(dany)ci=dci;
    /* Keep the crowd blend repair without constructing projection twins. */
    if(mc7_uw_on()<=0)return next(dev,cache,n,ci,a,out);
    /* 118.40.80: every pipeline whose vertex shader carries the constant is
     * made as asked (k = 1: shadow maps, reflections, atlases, cube maps)
     * and once more with k, bound only while the viewport is screen-shaped.
     * 118.40.82: also pipelines whose fragment shader rebuilds a position from
     * the pixel (1 / k there), and the twin is made beside the pipeline. */
    float k=mc7_uw_k();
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
        uint64_t vh=0,fh=0;
        int vc=mc7_uw_class_hash(ci[i].pStages[vs].module,&vh),fc=fs>=0?mc7_uw_class_hash(ci[i].pStages[fs].module,&fh):0;
        gate[i]=mc7_uw_gate_is_module(ci[i].pStages[vs].module);
        bool fc_title=p1_title("/0100C49025D3E000");
        const VkPipelineRenderingCreateInfo *ri=NULL;
        for(const VkBaseInStructure *p=(const VkBaseInStructure *)ci[i].pNext;p;p=p->pNext)
            if(p->sType==VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)ri=(const VkPipelineRenderingCreateInfo *)p;
        bool mask=mc7_uw_mask_pair(vh,fh,vc,fc_title,ri);
        bool vsq=vc==1||vc==2||vc==4||mask;
        bool camera_uv=fc_title&&fc==MC7_UW_CLASS_CAMERA_UV&&mc7_uw_fc_uv_target(fh).mul!=0;
        bool fsq=fc==3||camera_uv;
        if(mask){static atomic_uint mcount;unsigned z=atomic_fetch_add(&mcount,1)+1;
            if(z<=32)LOGI("P42 FC27 R8 shadow-mask candidate vs %016llx fs %016llx: orthographic squeeze twin requested",(unsigned long long)vh,(unsigned long long)fh);}
        const VkPipelineDepthStencilStateCreateInfo *ds=ci[i].pDepthStencilState;
        const VkPipelineColorBlendStateCreateInfo *cb=ci[i].pColorBlendState;
        bool blended=cb&&cb->attachmentCount==1&&cb->pAttachments&&cb->pAttachments[0].blendEnable;
        /* Require known static depth state or a blended colour-only pipeline.
         * Dynamic depth state is not assumed disabled. */
        bool dynamic_depth=false;
        const VkPipelineDynamicStateCreateInfo *dy=ci[i].pDynamicState;
        if(dy&&dy->pDynamicStates)for(uint32_t d=0;d<dy->dynamicStateCount;d++){
            VkDynamicState x=dy->pDynamicStates[d];
            if(x==VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE||x==VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE)dynamic_depth=true;
        }
        bool known_reconstruct=fc_title&&fsq&&mc7_uw_fc_ndc_id(fh)!=0;
        if(!dynamic_depth&&(!fsq||known_reconstruct)&&mc7_uw_native_overlay(vc,fc_title,ds&&ds->depthWriteEnable,ds&&ds->depthTestEnable,blended)){
            static atomic_uint overlays;unsigned q=atomic_fetch_add(&overlays,1)+1;
            if(q<=32)LOGI("P42 FC27 native pulled overlay candidate: vs %016llx fs %016llx",(unsigned long long)vh,(unsigned long long)fh);
            vsq=false;
        }
        /* P40.92: only remap the material's screen sample when its own
         * scene vertex projection is squeezed too; never on native overlays. */
        if(camera_uv&&(!vsq||!ri||!ri->colorAttachmentCount||!ri->pColorAttachmentFormats)){fsq=false;camera_uv=false;}
        if(!vsq&&!fsq){
            if(fc_title&&vh&&fh&&blended){static atomic_uint flat;unsigned q=atomic_fetch_add(&flat,1)+1;
                if(q<=128)LOGI("P42 FC27 native blended pipeline: vs %016llx fs %016llx class %d depth test %d write %d",(unsigned long long)vh,(unsigned long long)fh,vc,ds?ds->depthTestEnable:0,ds?ds->depthWriteEnable:0);}
            continue;
        }
        /* 118.40.81: a 16-bit depth target is a shadow map (FC 27 and Unreal
         * draw their scenes with 24/32-bit depth): never squeezed, even when
         * its viewport is 16:9 (118.40.80: FC 27's ground shadows moved). */

        if(mc7_uw_shadow_target(ri,fc_title?ci[i].pRasterizationState:NULL)){
            atomic_fetch_add_explicit(&shadow,1,memory_order_relaxed);
            if(!mc7_uw_shadow_reconstruct(fh,fc,fc_title,ri)){
                if(known_reconstruct)LOGI("P42 shadow reconstruct %016llx: depth-only/unknown target kept native",(unsigned long long)fh);
                continue;
            }
            vsq=false;
        }
        if(known_reconstruct){static atomic_uint recon;unsigned q=atomic_fetch_add(&recon,1)+1;
            if(q<=64)LOGI("P42 shadow reconstruct %016llx: vs %016llx class %d vertex squeeze %d inverse NDC %d colours %u depth %d",
                (unsigned long long)fh,(unsigned long long)vh,vc,vsq,fsq,ri?ri->colorAttachmentCount:0,ri?(int)ri->depthAttachmentFormat:0);
        }
        struct mc7_uw_job *j=calloc(1,sizeof(*j));if(!j)continue;
        memcpy(j->st,ci[i].pStages,ci[i].stageCount*sizeof(VkPipelineShaderStageCreateInfo));
        bool ok=true;
        if(vsq){ok=mc7_uw_spec(&ci[i].pStages[vs],MC7_UW_SPEC,k,&j->sp[0],j->me[0],j->data[0]);j->st[vs].pSpecializationInfo=&j->sp[0];}
        if(ok&&fsq){float factor=mc7_uw_fragment_factor(fc,k);ok=mc7_uw_spec(&ci[i].pStages[fs],MC7_UW_SPEC_INV,factor,&j->sp[1],j->me[1],j->data[1]);j->st[fs].pSpecializationInfo=&j->sp[1];
            if(ok&&camera_uv){static atomic_uint uvlog;unsigned q=atomic_fetch_add(&uvlog,1)+1;if(q<=64)LOGI("P42 FC27 camera-linked lighting UV vs %016llx fs %016llx vertex k %.4f sample k %.4f",(unsigned long long)vh,(unsigned long long)fh,k,factor);}}
        if(!ok){free(j);continue;}
        j->ci=ci[i];j->ci.pStages=j->st;
        j->ci.flags&=~(VkPipelineCreateFlags)VK_PIPELINE_CREATE_DERIVATIVE_BIT;j->ci.basePipelineHandle=VK_NULL_HANDLE;j->ci.basePipelineIndex=-1;
        j->next=next;j->dev=dev;j->cache=cache;j->a=a;j->r=VK_ERROR_UNKNOWN;j->vsh=vh;j->fsh=fh;
        jobs[i]=j;
    }
    bool wait=mc7_uw_waiting_thread();
    if(wait)for(uint32_t i=0;i<n;i++)if(jobs[i])jobs[i]->threaded=pthread_create(&jobs[i]->th,NULL,mc7_uw_job_run,jobs[i])==0;
    VkResult r=next(dev,cache,n,ci,a,out);
    for(uint32_t i=0;i<n;i++){
        struct mc7_uw_job *j=jobs[i];
        if(gate[i]&&out[i])mc7_uw_gate_pipe(out[i]);
        if(!j)continue;
        if(j->threaded)pthread_join(j->th,NULL);
        else if(out[i])mc7_uw_job_run(j);
        VkPipeline v=j->out;bool good=j->r==VK_SUCCESS&&v;uint64_t jv=j->vsh,jf=j->fsh;
        free(j);
        if(!good){if(mc7_uw_fc_ndc_id(jf))LOGI("P42 shadow reconstruct twin failed fs %016llx",(unsigned long long)jf);if(v){PFN_vkDestroyPipeline d=(PFN_vkDestroyPipeline)vendor_device_proc(dev,"vkDestroyPipeline");if(d)d(dev,v,a);}
            atomic_fetch_add_explicit(&failed,1,memory_order_relaxed);continue;}
        if(!out[i]||!mc7_uw_pair_put(out[i],v,jv,jf)){PFN_vkDestroyPipeline d=(PFN_vkDestroyPipeline)vendor_device_proc(dev,"vkDestroyPipeline");if(d)d(dev,v,a);continue;}
        if(gate[i])mc7_uw_gate_pipe(v);
        if(mc7_uw_fc_ndc_id(jf)){static atomic_uint ok_recon;unsigned z=atomic_fetch_add(&ok_recon,1)+1;
            if(z<=64)LOGI("P42 shadow reconstruct twin ready fs %016llx",(unsigned long long)jf);}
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
struct mc7_uw_cbs { VkCommandBuffer cb; VkPipeline bound,eff; bool rendering,area,vp_set,vp,gate; uint32_t aw,ah; float vw,vh; };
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
    if(w<64.0f||h<36.0f)return false;   /* 118.40.83: 320x180 before; reduced-size screen passes too */
    float a=w/h;
    return a>1.7244f&&a<1.8311f;
}
static bool mc7_uw_screen(const struct mc7_uw_cbs *s){
    /* A screen-shaped viewport inside a shadow atlas is not a screen pass.
     * FC27 requires the render area too; other titles retain old policy. */
    return s->rendering&&s->gate&&(s->vp_set?s->vp:s->area)&&
        (!p1_title("/0100C49025D3E000")||s->area);
}
/* 118.40.83: what the device does with the twins (bounded logs): each new
 * (vertex shader, fragment shader, render area, viewport, twin bound or not),
 * and each new render target shape. */
static pthread_mutex_t mc7_uw_dmu=PTHREAD_MUTEX_INITIALIZER;
static uint64_t mc7_uw_dseen[1024];static unsigned mc7_uw_dn;
static bool mc7_uw_diag_new(uint64_t key){
    if(!key)key=1;
    bool fresh=false;pthread_mutex_lock(&mc7_uw_dmu);
    unsigned h=(unsigned)((key*0x9e3779b97f4a7c15ull)>>54)&1023u;
    for(unsigned i=0;i<1024;i++,h=(h+1)&1023u){
        if(!mc7_uw_dseen[h]){if(mc7_uw_dn<700){mc7_uw_dseen[h]=key;mc7_uw_dn++;fresh=true;}break;}
        if(mc7_uw_dseen[h]==key)break;
    }
    pthread_mutex_unlock(&mc7_uw_dmu);return fresh;
}
static uint64_t mc7_uw_mix(uint64_t h,uint64_t v){h^=v+0x9e3779b97f4a7c15ull+(h<<6)+(h>>2);return h*0xff51afd7ed558ccdull;}
static void mc7_uw_diag_bind(const struct mc7_uw_cbs *s,VkPipeline p,bool used){
    uint64_t vsh=0,fsh=0;
    if(!mc7_uw_twin_h(p,&vsh,&fsh))return;
    uint64_t key=mc7_uw_mix(mc7_uw_mix(mc7_uw_mix(vsh,fsh),((uint64_t)s->aw<<32)|s->ah),
        mc7_uw_mix(((uint64_t)(uint32_t)s->vw<<32)|(uint32_t)s->vh,(uint64_t)used|((uint64_t)s->rendering<<1)|((uint64_t)s->gate<<2)|((uint64_t)s->vp_set<<3)));
    if(mc7_uw_diag_new(key))LOGI("P42 ultrawide pass: vs %016llx fs %016llx area %ux%u viewport %.0fx%.0f%s rendering %d gate %d: %s",
        (unsigned long long)vsh,(unsigned long long)fsh,s->aw,s->ah,s->vw,s->vh,s->vp_set?"":" (not set)",s->rendering,s->gate,used?"squeezed twin":"as drawn");
}
static void mc7_uw_settle(VkCommandBuffer cb,struct mc7_uw_cbs *s){
    if(!s->bound)return;
    VkPipeline t=mc7_uw_screen(s)?mc7_uw_twin(s->bound):VK_NULL_HANDLE,want=t?t:s->bound;
    if(want==s->eff)return;
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_uw_bind_next);
    if(b){b(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,want);s->eff=want;}
    if(s->rendering)mc7_uw_diag_bind(s,s->bound,t!=VK_NULL_HANDLE);
}
static VKAPI_ATTR void VKAPI_CALL mc7_uw_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline p){
    PFN_vkCmdBindPipeline b=atomic_load(&mc7_uw_bind_next);if(!b)return;
    if(bp!=VK_PIPELINE_BIND_POINT_GRAPHICS){b(cb,bp,p);return;}
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    mc7_dt_crowd=atomic_load_explicit(&mc7_uw_gate_n,memory_order_relaxed)&&mc7_uw_gate_seen(p);
    VkPipeline t=mc7_uw_screen(s)?mc7_uw_twin(p):VK_NULL_HANDLE,want=t?t:p;
    b(cb,bp,want);
    s->bound=p;s->eff=want;
    if(s->rendering)mc7_uw_diag_bind(s,p,t!=VK_NULL_HANDLE);
}
static void mc7_uw_begin_common(VkCommandBuffer cb,const VkRenderingInfo *ri){
    struct mc7_uw_cbs *s=mc7_uw_cb(cb,true);
    s->rendering=true;   /* (the viewport is dynamic state: it carries over) */
    s->gate=mc7_uw_gate_open();
    s->aw=ri?ri->renderArea.extent.width:0;s->ah=ri?ri->renderArea.extent.height:0;
    s->area=ri&&ri->layerCount<=1&&!ri->viewMask&&mc7_uw_shape((float)ri->renderArea.extent.width,(float)ri->renderArea.extent.height);
    if(ri){uint64_t key=mc7_uw_mix(mc7_uw_mix(0x7a72ull,((uint64_t)s->aw<<32)|s->ah),
            ((uint64_t)ri->colorAttachmentCount<<8)|((uint64_t)(ri->pDepthAttachment!=NULL)<<1)|(uint64_t)(ri->pStencilAttachment!=NULL)|((uint64_t)ri->layerCount<<16));
        if(mc7_uw_diag_new(key))LOGI("P42 ultrawide target: area %ux%u at %d,%d, %u colour, depth %d, stencil %d, layers %u: %s",
            s->aw,s->ah,ri->renderArea.offset.x,ri->renderArea.offset.y,ri->colorAttachmentCount,ri->pDepthAttachment!=NULL,ri->pStencilAttachment!=NULL,ri->layerCount,
            s->area?"screen-shaped":"not screen-shaped");}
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
    s->vp_set=true;s->vp=mc7_uw_shape(v[0].width,v[0].height);s->vw=v[0].width;s->vh=v[0].height;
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
    if(!f||!name)return f;
    bool uw=mc7_uw_on()>0;
#define UWR(n,slot,T,fn) if(!strcmp(name,n)){atomic_store(&slot,(T)f);return (PFN_vkVoidFunction)fn;}
    if(uw||mc7_dual_on()>0){
        UWR("vkCreateGraphicsPipelines",mc7_uw_pipes_next,PFN_vkCreateGraphicsPipelines,mc7_uw_pipelines)
    }
    if(!uw)return f;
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
