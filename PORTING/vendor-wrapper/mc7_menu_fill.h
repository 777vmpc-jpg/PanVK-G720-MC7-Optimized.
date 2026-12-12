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
static atomic_ullong p52_vp_hits,p52_sc_hits,p52_native_clip_hits;
/* Peanuts 0.2.0 sets viewport then scissor on its replay thread. The narrow
 * path below only lifts a clip inside a full, already-wide viewport; it
 * does not rescale the viewport, vertices, image, controls or camera. */
static __thread VkCommandBuffer p52_wide_cb;
static __thread uint32_t p52_wide_w,p52_wide_h;
static inline bool p52_native_clip(const VkRect2D *r,uint32_t fw,uint32_t fh){
    if(!r||fw>16384||fh>8192||fh<540||!fw||
       p52_abs((double)fw/fh-20.0/9.0)>0.02||
       r->offset.x<=0||r->offset.y!=0||r->extent.height!=fh||
       r->extent.width>=fw||
       p52_abs((double)r->extent.width/fh-16.0/9.0)>0.015)return false;
    const double left=(double)r->offset.x,right=(double)fw-(left+r->extent.width);
    return right>0&&p52_abs(left-right)<=3.0;
}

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
static void p52_note(atomic_ullong *n,const char *what,double fw,double h){
    const unsigned long long k=atomic_fetch_add(n,1)+1;
    if(k==1||k==100||k==10000||k==1000000)
        LOGI("P52 menu fill: %llu %s widened (frame %.0fx%.0f)",k,what,fw,h);
}
static VKAPI_ATTR void VKAPI_CALL p52_set_viewport(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkViewport *v){
    PFN_vkCmdSetViewport next=atomic_load(&p52_native_vp);
    if(!next)return;
    if(first==0){
        p52_wide_cb=VK_NULL_HANDLE;p52_wide_w=p52_wide_h=0;
        if(v&&n==1&&p52_on()&&p1_host_20(getenv("DM_BUILD_COMMIT"))){
            const double w=v[0].width,h=p52_abs(v[0].height);
            const double top=v[0].height<0?(double)v[0].y+v[0].height:v[0].y;
            if(w>=1.0&&w<=16384.0&&h>=540.0&&h<=8192.0&&p52_abs(w/h-20.0/9.0)<=0.02
                    &&p52_abs(v[0].x)<0.25&&p52_abs(top)<0.25){
                p52_wide_cb=cb;p52_wide_w=(uint32_t)(w+0.5);p52_wide_h=(uint32_t)(h+0.5);
            }
        }
    }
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
        }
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
        if(first==0&&n==1&&cb==p52_wide_cb&&p52_native_clip(&r[i],p52_wide_w,p52_wide_h)){
            t[i].offset.x=0;t[i].extent.width=p52_wide_w;changed=true;
            p52_note(&p52_native_clip_hits,"native 20:9 scissors without viewport scaling",p52_wide_w,p52_wide_h);
        }else if(r[i].offset.y==0&&p52_match(r[i].offset.x,r[i].extent.width,r[i].extent.height,&fw)){
            t[i].offset.x=0;t[i].extent.width=(uint32_t)(fw+0.5);changed=true;
            p52_note(&p52_sc_hits,"scissors",fw,r[i].extent.height);
        }
    }
    next(cb,first,n,changed?t:r);
}
#endif
