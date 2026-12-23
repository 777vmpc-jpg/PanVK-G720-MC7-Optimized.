/* SPDX-License-Identifier: GPL-3.0-or-later
 * P62 (118.40.114): FC 27's pillarboxed pictures over the whole frame.
 *
 * With the native 20:9 camera (mc7_fc_native_camera.h) the game lays its
 * menus out over a 20:9 screen: text and panels reach the sides (test of
 * 118.40.113, 12-10: the menu column at 8 % of the screen's width), but a
 * 16:9 picture (menu backgrounds, the scene shown behind the menus, the
 * title screen, movies) is fitted into it: a box 80 % wide (16:9 over
 * 20:9), full height, black at the sides. No viewport or scissor makes that
 * box (P52 never matched), so it is in the vertices. P61 (118.40.113)
 * widened every 2D layer from the centre: wrong for this layout (the text is
 * already wide) and it never came on (it was decided before DM_TEMP).
 *
 * Here a vertex shader gets, before each return of its entry point: a
 * vertex at a corner of that box (|x| = 0.8 w and |y| = w, each within
 * 0.3 %, w > 0) is moved to the frame's side (x = +-w). A picture fitted that
 * way covers the frame, stretched 1.25x across; a black bar drawn beside it
 * gets no width. Text, icons and panels that do not reach the frame's top
 * and bottom at that line stay where they are.
 *
 * Which shaders: 2D (a constant w, with or without vertex attributes) and
 * projected ones that pull their vertices from buffers (FC 27's UI: its
 * menus and the scene composited into them, 118.40.81, whose w is not
 * always 1); never a projected shader with vertex attributes (the 3D world
 * and its shadow maps), nor the crowd (e38404aa6d2bcaa9, skipped by the
 * caller). Baked into the module: no specialization constant, no second
 * pipeline, nothing per draw.
 * FC 27 only (its main build or title) with the native camera plan active;
 * MC7_FC_BG_FILL=0 turns it off. */
#pragma once
#include "mc7_uw.h"

static int mc7_bg_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    const bool fc=mc7_fc_camera_build()||p1_title("/0100C49025D3E000");
    const char *t=getenv("DM_TEMP");
    if(fc&&mc7_fc_camera_plan_active()){
        const char *e=getenv("MC7_FC_BG_FILL");
        /* B20-r2: physical FC hotfix log still showed two P69 pipelines
         * and the user reported incorrect lighting. Keep the native P67
         * 20:9 plan; default both heuristic fill paths off for this exact
         * host/title. Explicit diagnostic opt-in remains available.
         * This is an isolation test, not proof P69 caused the defect. */
        if(mc7_b19_menu_variant_only(getenv("DM_BUILD_COMMIT")))
            v=e&&!strcmp(e,"1");
        else v=!(e&&!strcmp(e,"0"));
    }
    else if(t&&*t)v=0;     /* the title is known: not FC 27 with its camera plan */
    else return 0;         /* not decided yet (probe device, readiness open): asked again */
    int u=-1;
    if(atomic_compare_exchange_strong(&on,&u,v)&&fc)
        LOGI("P62 FC 27 background fill (16:9 pictures fitted in the 20:9 frame drawn to its sides): %s (MC7_FC_BG_FILL=0 off)",v?"on":"off");
    return atomic_load(&on);
}
static uint32_t mc7_bg_bits(float f){uint32_t b;memcpy(&b,&f,4);return b;}
/* The corner band and what is done there. scale 0: the vertex moved to the
 * frame's side, x = +-w (P62); scale > 0: x multiplied by it (P69). */
/* world (P100): also a projected shader with vertex attributes; any_w: vertices behind the eye too. */
struct mc7_bg_band { float xlo,xhi,ylo,yhi,scale; bool world,any_w; };
static const struct mc7_bg_band mc7_bg_band_p62={0.797f,0.803f,0.997f,1.003f,0.0f,false,false};
/* P69 (118.40.123): FC 27's menu pictures are not flat. The 113 screenshot
 * (2712x1220) has the menu background's sides leaning: x = 0.793 w at the
 * frame's top, 0.811 w at its bottom (a picture tilted in 3D, its corners
 * beyond P62's 0.3 % band). So, for the pipelines that draw into the 8-bit
 * frame (mc7_vendor_hal.c, p40_dual_create), a corner with |x| from 0.775 w
 * to 0.83 w at the frame's top or bottom (|y| from 0.98 w to 1.1 w) has its
 * x multiplied by 1.29: the whole picture, tilted or flat, covers the frame
 * (0.775 x 1.29 = 1.0) and keeps its shape, stretched across. */
static const struct mc7_bg_band mc7_bg_band_p69={0.775f,0.83f,0.98f,1.10f,1.29f,false,false};
/* malloc'd module with the snap, or NULL; *cls 1 = projected, vertices pulled
 * from buffers; 2 = constant w with vertex attributes; 3 = constant w without. */
static uint32_t *mc7_bg_vs_ex(const uint32_t *w,size_t nw,size_t *out_n,int *cls,const struct mc7_bg_band *band){
    *cls=0;
    const bool scale=band&&band->scale>0.0f;
    if(!w||nw<6||w[0]!=0x07230203u)return NULL;
    uint32_t bound=w[3];if(!bound||bound>(1u<<22))return NULL;
    uint32_t entry_fn=0,pos_var=0,pos_struct=0,pos_member=0,block_var=0,t_float=0,t_v4=0,t_int=0,t_bool=0;
    size_t first_fn=0;bool inputs=false,w_calc=false,odd=false,struct_v4=false;unsigned stores=0;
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
                     if(a[1]==11&&len>=4&&a[2]==0)pos_var=a[0];}                           /* BuiltIn Position */
                 break;
        case 72: if(len>=5&&a[2]==11&&a[3]==0){pos_struct=a[0];pos_member=a[1];}break;    /* OpMemberDecorate BuiltIn Position */
        case 20: if(len>=2&&a[0]<bound){vsz[a[0]]=1;if(!t_bool)t_bool=a[0];}break;
        case 22: if(len>=3&&a[0]<bound){vsz[a[0]]=1;if(a[1]==32&&!t_float)t_float=a[0];}break;
        case 21: if(len>=4&&a[0]<bound){vsz[a[0]]=1;if(a[1]==32&&!t_int)t_int=a[0];}break;
        case 23: if(len>=4&&a[0]<bound){vsz[a[0]]=(uint8_t)(a[2]<=4?a[2]:0);if(t_float&&a[1]==t_float&&a[2]==4&&!t_v4)t_v4=a[0];}break;
        case 30: if(pos_struct&&a[0]==pos_struct&&pos_member+2<len&&t_v4&&a[1+pos_member]==t_v4)struct_v4=true;break;   /* OpTypeStruct gl_PerVertex */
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
        i+=len;
    }
    if(!entry_fn||!first_fn||!t_float||!t_v4||odd||!stores)goto done;
    if(!pos_var&&!(block_var&&struct_v4))goto done;
    if(pos_var&&(!var_ptr[pos_var]||ptr_sc[var_ptr[pos_var]]!=3||ptr_pointee[var_ptr[pos_var]]!=t_v4))goto done;
    if(w_calc&&inputs&&!(band&&band->world))goto done;   /* the 3D world and its shadow maps: as drawn */
    int kind=w_calc?1:inputs?2:3;
    /* Classification-only mode: identical structural checks, but no
     * output allocation, instruction emission or discarded module. */
    if(!band){*cls=kind;goto done;}
    uint32_t next=bound;
    uint32_t p_out_v4=0,c_member=0,new_int=0,new_bool=0;
    if(pos_var)block_var=0;
    if(block_var){
        p_out_v4=next++;
        if(!t_int)new_int=t_int=next++;
        c_member=next++;
    }
    if(!t_bool)new_bool=t_bool=next++;
    const uint32_t c_zero=next++,c_xlo=next++,c_xhi=next++,c_ylo=next++,c_yhi=next++,c_scale=scale?next++:0;
    mc7_uw_vec v={0};
    for(size_t i=0;i<5;i++)mc7_uw_push(&v,w[i]);
    bool in_entry=false;
    for(size_t i=5;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(i==first_fn){
            if(block_var){
                if(new_int){uint32_t o[3]={new_int,32,0};mc7_uw_ins(&v,21,o,3);}                       /* OpTypeInt 32 0 */
                { uint32_t o[3]={p_out_v4,3,t_v4};mc7_uw_ins(&v,32,o,3); }                               /* OpTypePointer Output vec4 */
                { uint32_t o[3]={t_int,c_member,pos_member};mc7_uw_ins(&v,43,o,3); }
            }
            if(new_bool){uint32_t o[1]={new_bool};mc7_uw_ins(&v,20,o,1);}                                /* OpTypeBool */
            { uint32_t o[3]={t_float,c_zero,band->any_w?0xff7fffffu:0u};mc7_uw_ins(&v,43,o,3); }          /* 0.0; any w: the lowest float */
            { uint32_t o[3]={t_float,c_xlo,mc7_bg_bits(band->xlo*band->xlo)};mc7_uw_ins(&v,43,o,3); }      /* |x| / w from (P62 0.797) */
            { uint32_t o[3]={t_float,c_xhi,mc7_bg_bits(band->xhi*band->xhi)};mc7_uw_ins(&v,43,o,3); }      /* to (0.803) */
            { uint32_t o[3]={t_float,c_ylo,mc7_bg_bits(band->ylo*band->ylo)};mc7_uw_ins(&v,43,o,3); }      /* |y| / w from (0.997) */
            { uint32_t o[3]={t_float,c_yhi,mc7_bg_bits(band->yhi*band->yhi)};mc7_uw_ins(&v,43,o,3); }      /* to (1.003) */
            if(scale){uint32_t o[3]={t_float,c_scale,mc7_bg_bits(band->scale)};mc7_uw_ins(&v,43,o,3);}  /* P69: the stretch */
        }
        if(op==54&&len>=3)in_entry=a[1]==entry_fn;
        if(op==253&&in_entry){                                                                          /* OpReturn */
            uint32_t ptr=pos_var;
            if(block_var){ptr=next++;uint32_t o[4]={p_out_v4,ptr,block_var,c_member};mc7_uw_ins(&v,65,o,4);}
            const uint32_t p=next++,x=next++,y=next++,wc=next++,ww=next++,xx=next++,yy=next++,
                xl=next++,xh=next++,yl=next++,yh=next++,b1=next++,b2=next++,b3=next++,b4=next++,b5=next++,
                a1=next++,a2=next++,a3=next++,snap=next++,right=scale?0:next++,nw_=scale?0:next++,sx=next++,xn=next++,p2=next++;
            { uint32_t o[3]={t_v4,p,ptr};mc7_uw_ins(&v,61,o,3); }                                         /* OpLoad */
            { uint32_t o[4]={t_float,x,p,0};mc7_uw_ins(&v,81,o,4); }                                      /* OpCompositeExtract */
            { uint32_t o[4]={t_float,y,p,1};mc7_uw_ins(&v,81,o,4); }
            { uint32_t o[4]={t_float,wc,p,3};mc7_uw_ins(&v,81,o,4); }
            { uint32_t o[4]={t_float,ww,wc,wc};mc7_uw_ins(&v,133,o,4); }                                  /* OpFMul */
            { uint32_t o[4]={t_float,xx,x,x};mc7_uw_ins(&v,133,o,4); }
            { uint32_t o[4]={t_float,yy,y,y};mc7_uw_ins(&v,133,o,4); }
            { uint32_t o[4]={t_float,xl,ww,c_xlo};mc7_uw_ins(&v,133,o,4); }
            { uint32_t o[4]={t_float,xh,ww,c_xhi};mc7_uw_ins(&v,133,o,4); }
            { uint32_t o[4]={t_float,yl,ww,c_ylo};mc7_uw_ins(&v,133,o,4); }
            { uint32_t o[4]={t_float,yh,ww,c_yhi};mc7_uw_ins(&v,133,o,4); }
            { uint32_t o[4]={t_bool,b1,xx,xl};mc7_uw_ins(&v,190,o,4); }                                   /* OpFOrdGreaterThanEqual */
            { uint32_t o[4]={t_bool,b2,xx,xh};mc7_uw_ins(&v,188,o,4); }                                   /* OpFOrdLessThanEqual */
            { uint32_t o[4]={t_bool,b3,yy,yl};mc7_uw_ins(&v,190,o,4); }
            { uint32_t o[4]={t_bool,b4,yy,yh};mc7_uw_ins(&v,188,o,4); }
            { uint32_t o[4]={t_bool,b5,wc,c_zero};mc7_uw_ins(&v,186,o,4); }                               /* OpFOrdGreaterThan */
            { uint32_t o[4]={t_bool,a1,b1,b2};mc7_uw_ins(&v,167,o,4); }                                   /* OpLogicalAnd */
            { uint32_t o[4]={t_bool,a2,b3,b4};mc7_uw_ins(&v,167,o,4); }
            { uint32_t o[4]={t_bool,a3,a1,a2};mc7_uw_ins(&v,167,o,4); }
            { uint32_t o[4]={t_bool,snap,a3,b5};mc7_uw_ins(&v,167,o,4); }
            if(scale){uint32_t o[4]={t_float,sx,x,c_scale};mc7_uw_ins(&v,133,o,4);}                      /* P69: x stretched */
            else{
                { uint32_t o[4]={t_bool,right,x,c_zero};mc7_uw_ins(&v,186,o,4); }
                { uint32_t o[3]={t_float,nw_,wc};mc7_uw_ins(&v,127,o,3); }                                /* OpFNegate */
                { uint32_t o[5]={t_float,sx,right,wc,nw_};mc7_uw_ins(&v,169,o,5); }                       /* OpSelect: the side */
            }
            { uint32_t o[5]={t_float,xn,snap,sx,x};mc7_uw_ins(&v,169,o,5); }
            { uint32_t o[5]={t_v4,p2,xn,p,0};mc7_uw_ins(&v,82,o,5); }                                     /* OpCompositeInsert */
            { uint32_t o[2]={ptr,p2};mc7_uw_ins(&v,62,o,2); }                                             /* OpStore */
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
static uint32_t *mc7_bg_vs(const uint32_t *w,size_t nw,size_t *out_n,int *cls){return mc7_bg_vs_ex(w,nw,out_n,cls,&mc7_bg_band_p62);}
static inline int mc7_bg_classify(const uint32_t *w,size_t nw){
    int cls=0;size_t ignored=0;
    (void)mc7_bg_vs_ex(w,nw,&ignored,&cls,NULL);
    return cls;
}
/* the log of the modules that got the snap (first 16, then every 64th) */
static void mc7_bg_note(uint64_t h,int cls){
    static atomic_uint n,by[4];
    unsigned k=atomic_fetch_add(&n,1)+1;
    if(cls>0&&cls<4)atomic_fetch_add(&by[cls],1);
    if(k<=16||!(k&63u))
        LOGI("P62 background fill: %u vertex shaders (pulled projected %u, 2D with attributes %u, 2D without %u; last %016llx)",
            k,atomic_load(&by[1]),atomic_load(&by[2]),atomic_load(&by[3]),(unsigned long long)h);
}
/* P69 (118.40.123): FC 27's menus and title over the whole screen, tilted
 * pictures included. P62 stays in every module as it was; a vertex module P62
 * took is also made with the P69 band (mc7_bg_band_p69, then the passes the
 * module hook runs after P62) and kept here, and a pipeline whose colour
 * targets are all 8-bit UNORM / sRGB (the frame the menus are drawn into; the
 * 3D scene and the crowd draw into float targets) gets that copy for its one
 * vkCreateGraphicsPipelines call. Wherever P62 is on; MC7_FC_MENU_FILL2=0 off. */
static int mc7_bg69_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    const int bg=mc7_bg_on();
    if(bg<=0&&!(getenv("DM_TEMP")&&*getenv("DM_TEMP")))return 0;   /* not decided yet: asked again */
    const char *e=getenv("MC7_FC_MENU_FILL2");
    v=bg>0&&!(e&&!strcmp(e,"0"));
    int u=-1;
    if(atomic_compare_exchange_strong(&on,&u,v)&&bg>0)
        LOGI("P69 FC 27 menu fill (tilted 16:9 pictures in the 8-bit frame stretched 1.29x over it): %s (MC7_FC_MENU_FILL2=0 off)",v?"on":"off");
    return atomic_load(&on);
}
/* B20: format alone is not enough to identify a menu. Keep the
 * existing P69 variant away from depth/stencil-tested scene draws.
 * Dynamic depth/stencil enables are unknown at pipeline creation;
 * reject them rather than guess. This is a conservative heuristic,
 * not proof that the remaining 8-bit pipelines are UI. */
static inline bool mc7_b20_flat_fill(const VkGraphicsPipelineCreateInfo *ci){
    if(!ci)return false;
    const VkPipelineDepthStencilStateCreateInfo *ds=ci->pDepthStencilState;
    if(ds&&(ds->depthTestEnable||ds->depthWriteEnable||ds->depthBoundsTestEnable||ds->stencilTestEnable))return false;
    const VkPipelineDynamicStateCreateInfo *dyn=ci->pDynamicState;
    if(dyn){
        if(dyn->dynamicStateCount&&!dyn->pDynamicStates)return false;
        for(uint32_t i=0;i<dyn->dynamicStateCount;i++){
            switch(dyn->pDynamicStates[i]){
            case VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE:
            case VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE:
            case VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE:
            case VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE:return false;
            default:break;
            }
        }
    }
    return true;
}
struct mc7_bg69_e { VkShaderModule m; uint64_t h; uint32_t *w; size_t n; struct mc7_bg69_e *next; };
static struct mc7_bg69_e *mc7_bg69_map[64];
static pthread_mutex_t mc7_bg69_mu=PTHREAD_MUTEX_INITIALIZER;
static size_t mc7_bg69_total;
static atomic_int mc7_bg69_used;
static atomic_uint mc7_bg69_kept;
static unsigned mc7_bg69_key(VkShaderModule m){return (unsigned)(((uintptr_t)m^((uintptr_t)m>>9))&63u);}
/* keeps w (malloc'd) as the P69 words of module m (hash h) */
static void mc7_bg69_put(VkShaderModule m,uint64_t h,uint32_t *w,size_t n){
    struct mc7_bg69_e *e=malloc(sizeof(*e));
    if(!e||!m){free(e);free(w);return;}
    pthread_mutex_lock(&mc7_bg69_mu);
    if(mc7_bg69_total+n*4>(32u<<20)){pthread_mutex_unlock(&mc7_bg69_mu);free(e);free(w);return;}
    e->m=m;e->h=h;e->w=w;e->n=n;unsigned k=mc7_bg69_key(m);e->next=mc7_bg69_map[k];mc7_bg69_map[k]=e;mc7_bg69_total+=n*4;
    pthread_mutex_unlock(&mc7_bg69_mu);
    atomic_store(&mc7_bg69_used,1);
    unsigned c=atomic_fetch_add(&mc7_bg69_kept,1)+1;
    if(c<=8||!(c&63u))LOGI("P69 menu fill: %u vertex modules with the stretch kept (last %016llx)",c,(unsigned long long)h);
}
static void mc7_bg69_forget(VkShaderModule m){
    if(!atomic_load(&mc7_bg69_used))return;
    pthread_mutex_lock(&mc7_bg69_mu);
    struct mc7_bg69_e **p=&mc7_bg69_map[mc7_bg69_key(m)];while(*p&&(*p)->m!=m)p=&(*p)->next;
    if(*p){struct mc7_bg69_e *e=*p;*p=e->next;mc7_bg69_total-=e->n*4;free(e->w);free(e);}
    pthread_mutex_unlock(&mc7_bg69_mu);
}
/* a malloc'd copy of the P69 words of module m, or NULL; *h its hash */
static uint32_t *mc7_bg69_words(VkShaderModule m,size_t *n,uint64_t *h){
    if(!atomic_load(&mc7_bg69_used))return NULL;
    uint32_t *r=NULL;
    pthread_mutex_lock(&mc7_bg69_mu);
    for(struct mc7_bg69_e *e=mc7_bg69_map[mc7_bg69_key(m)];e;e=e->next)
        if(e->m==m){r=malloc(e->n*4);if(r){memcpy(r,e->w,e->n*4);*n=e->n;*h=e->h;}break;}
    pthread_mutex_unlock(&mc7_bg69_mu);
    return r;
}
