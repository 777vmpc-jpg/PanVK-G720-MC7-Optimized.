/* P52 (118.40.98): FC 27 menus over the whole 20:9 picture.
 *
 * With the native 20:9 camera (mc7_fc_native_camera.h) the game believes its
 * screen is 20:9, so its menus keep a 16:9 area in the middle of the 16:9
 * frame: a viewport/scissor centred horizontally, full height, 80 % wide
 * (16/9 over the shape). The rest of the frame stays black, the side bars of
 * the 95 test. Such a rectangle is widened to the full frame width here. The
 * frame size comes from the rectangle itself (width + 2 * x, height), which
 * must be 16:9, so the host's present to a 20:9 screen never matches.
 * MC7_FC_MENU_FILL=0 off. */
#ifndef MC7_MENU_FILL_H
#define MC7_MENU_FILL_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <vulkan/vulkan.h>

static inline double p52_abs(double v){return v<0?-v:v;}
static _Atomic(PFN_vkCmdSetViewport) p52_native_vp;
static _Atomic(PFN_vkCmdSetScissor) p52_native_sc;
static atomic_int p52_state=-1;   /* -1 unknown, 0 off, else on */
static _Atomic(float) p52_frac;   /* middle area / frame width */
static atomic_ullong p52_vp_hits,p52_sc_hits;

static int p52_on(void){
    int s=atomic_load(&p52_state);
    if(s>=0)return s;
    s=0;
    const char *e=getenv("MC7_FC_MENU_FILL"),*pa=getenv("DM_VK_PICTURE_ASPECT");
    int aw=0,ah=0;
    if(!(e&&!strcmp(e,"0"))&&p1_title("/0100C49025D3E000")&&pa&&sscanf(pa,"%d:%d",&aw,&ah)==2&&aw>0&&ah>0){
        const double shape=(double)aw/ah;
        if(shape>16.0/9.0+0.05&&shape<4.0){atomic_store(&p52_frac,(float)((16.0/9.0)/shape));s=1;}
    }
    if(p1_title("/0100C49025D3E000"))
        LOGI("P52 FC 27 menu fill: %s (picture %s; centred 16:9 areas widened to the frame; MC7_FC_MENU_FILL=0 off)",s?"on":"off",pa?pa:"16:9");
    atomic_store(&p52_state,s);
    return s;
}
/* x, w, h of a centred full-height rectangle; true when it is the middle area of a 16:9 frame */
static inline bool p52_match(double x,double w,double h,double *frame_w){
    if(!(x>0.5&&w>1.0&&h>1.0))return false;
    const double fw=w+2.0*x;
    if(p52_abs(fw/h-16.0/9.0)>0.012)return false;
    if(p52_abs(w/fw-(double)atomic_load(&p52_frac))>0.012)return false;
    *frame_w=fw;
    return true;
}
/* P72 (118.40.124): the 123 video still had the 16:9 box in FC 27's menus
 * (black from |x| = 0.8 w out) with P52 0 hits, P62 16 shaders and P69 16
 * pipelines on. Each distinct rectangle that starts right of the frame's
 * left edge and does not match (viewport, scissor, copy, blit) is logged
 * once, numbers only (first 48), so the next log says how the box is made. */
static atomic_uint p72_seen_n;
static _Atomic uint64_t p72_seen[48];
static void p72_rect(const char *what,double x,double y,double w,double h,double sw,double sh){
    if(!(x>0.5)||w<320.0||h<180.0||atomic_load_explicit(&p72_seen_n,memory_order_relaxed)>=48)return;
    uint64_t k=((uint64_t)what[0]<<56)^((uint64_t)(uint32_t)(x*4)<<40)^((uint64_t)(uint32_t)(w*4)<<20)^(uint64_t)(uint32_t)(h*4)^((uint64_t)(uint32_t)y<<48);
    if(!k)k=1;
    for(unsigned i=0;i<48;i++){
        uint64_t o=atomic_load_explicit(&p72_seen[i],memory_order_relaxed);
        if(o==k)return;
        if(!o){uint64_t z=0;
            if(atomic_compare_exchange_strong(&p72_seen[i],&z,k)){
                atomic_fetch_add(&p72_seen_n,1);
                LOGI("P72 menu box search: %s at %.1f,%.1f size %.1fx%.1f (source %.0fx%.0f; frame if centred %.1f, 16:9 %d)",
                     what,x,y,w,h,sw,sh,w+2.0*x,p52_abs((w+2.0*x)/(h>0?h:1)-16.0/9.0)<0.012);
                return;}
            if(z==k)return;
        }
    }
}
static void p52_note(atomic_ullong *n,const char *what,double fw,double h){
    const unsigned long long k=atomic_fetch_add(n,1)+1;
    if(k==1||k==100||k==10000||k==1000000)
        LOGI("P52 menu fill: %llu %s widened (frame %.0fx%.0f)",k,what,fw,h);
}
static VKAPI_ATTR void VKAPI_CALL p52_set_viewport(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkViewport *v){
    PFN_vkCmdSetViewport next=atomic_load(&p52_native_vp);
    if(!next)return;
    if(!v||!n||n>16||!p52_on()){next(cb,first,n,v);return;}
    VkViewport t[16];
    bool changed=false;
    for(uint32_t i=0;i<n;i++){
        t[i]=v[i];
        double fw;
        const double h=p52_abs((double)v[i].height);
        const double top=v[i].height<0?(double)v[i].y+v[i].height:(double)v[i].y;
        if(p52_abs(top)<0.5&&p52_match(v[i].x,v[i].width,h,&fw)){
            t[i].x=0.0f;t[i].width=(float)fw;changed=true;
            p52_note(&p52_vp_hits,"viewports",fw,h);
        }else p72_rect("viewport",v[i].x,top,v[i].width,h,0,0);
    }
    next(cb,first,n,changed?t:v);
}
static VKAPI_ATTR void VKAPI_CALL p52_set_scissor(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkRect2D *r){
    PFN_vkCmdSetScissor next=atomic_load(&p52_native_sc);
    if(!next)return;
    if(!r||!n||n>16||!p52_on()){next(cb,first,n,r);return;}
    VkRect2D t[16];
    bool changed=false;
    for(uint32_t i=0;i<n;i++){
        t[i]=r[i];
        double fw;
        if(r[i].offset.y==0&&p52_match(r[i].offset.x,r[i].extent.width,r[i].extent.height,&fw)){
            t[i].offset.x=0;t[i].extent.width=(uint32_t)(fw+0.5);changed=true;
            p52_note(&p52_sc_hits,"scissors",fw,r[i].extent.height);
        }else p72_rect("scissor",r[i].offset.x,r[i].offset.y,r[i].extent.width,r[i].extent.height,0,0);
    }
    next(cb,first,n,changed?t:r);
}
static bool p72_copy(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageCopy *g);
static bool p72_blit(VkCommandBuffer cb,VkImage src,VkImageLayout sl,VkImage dst,VkImageLayout dl,uint32_t n,const VkImageBlit *g,VkFilter f);
#endif
