/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdio.h>
#include <stdint.h>
#include "mc7_p1_host.h"
#include "mc7_fc_native_camera.h"
#include "mc7_fc_console.h"

/* The launcher supplies DM_ASPECT_PLAN only for a matching main. Its
 * loader checks each expected word. Never import one game's plan for
 * another game. A pack without PN_BUILD_ID still has the launcher's check. */
enum mc7_display_mode { MC7_DISPLAY_HOST, MC7_DISPLAY_NATIVE, MC7_DISPLAY_SHADER, MC7_DISPLAY_FC };
static inline bool mc7_display_plan(void){
    const char *rows=getenv("DM_ASPECT_PLAN"),*id=getenv("PN_BUILD_ID");
    if(!rows||!*rows)return false;
    if(!id||strlen(id)<32)return true;
    while(rows&&*rows){
        if(!strncasecmp(rows,id,32)&&rows[32]==',')return true;
        rows=strchr(rows,';');
        if(rows)rows++;
    }
    return false;
}
static inline bool mc7_display_enabled(void){
    const char *opt=getenv("MC7_AUTO_20_9");
    if(opt)return !strcmp(opt,"1");
    /* FC-Texturas 148 had automatic 20:9 enabled. Restore it only for
     * the selected FC profile, including the verified readiness hint
     * before DM_TEMP exists. Preserve the user's 0 override. */
    const char *temp=getenv("DM_TEMP"),*host=getenv("DM_BUILD_COMMIT");
    if(temp&&*temp)return mc7_fc148_profile(host,temp);
    if(host&&*host&&!p1_host_0221(host))return false;
    if(mc7_fc27_build())return true;
    if(getenv("PN_BUILD_ID")&&*getenv("PN_BUILD_ID"))return false;
    const char *variant=getenv("DM_PATCH_VARIANT");
    if(variant&&*variant)return false;
    static const char hint[]=MC7_FC_BUILD_655360 ",fps_f64,0xda67198/0x8,2,0,";
    for(const char *rows=getenv("DM_FPS_LOCK_ROWS");rows&&*rows;){
        if(!strncmp(rows,hint,sizeof(hint)-1))return true;
        rows=strchr(rows,';');if(rows)rows++;
    }
    return false;
}
static inline bool mc7_display_20_9(const char *s){
    unsigned w,h;char end;
    return s&&sscanf(s,"%u:%u%c",&w,&h,&end)==2&&w&&h&&(uint64_t)w*9==(uint64_t)h*20;
}
/* Called before the loader consumes native camera rows and again after
 * the launcher's final env. Never change resolution scale or opmode. */
static inline enum mc7_display_mode mc7_display_prepare(void){
    const char *tmp=getenv("DM_TEMP");
    bool ready=!tmp||!*tmp;
    const bool fcplan=mc7_fc_camera_plan_active()||mc7_fc_camera_selected();
    bool plan=fcplan||mc7_display_plan();
    if(!mc7_display_enabled())return MC7_DISPLAY_HOST;
    if(ready&&!plan)return MC7_DISPLAY_HOST;
    const char *host=getenv("DM_BUILD_COMMIT");
    if(!ready&&!p1_host_portable(host)&&!p1_host_recognized(host)&&!fcplan)return MC7_DISPLAY_HOST;
    /* B20-r3: Hogwarts on the exact 0.2.2.1 revision. P42 creates
     * extra projected pipelines but cannot change the game's inverse
     * camera matrices. The physical trace contains >=100 twins and
     * nine depth feedback shaders at 1280x720. Isolate the synthetic
     * projection, retain a verified native plan if present. No render
     * scale changes. Temporary fit / possible bars without such plan. */
    if(p1_host_0221(host)&&p1_title("/0100F7E00C70E000")){
        const char *id=getenv("PN_BUILD_ID");
        const bool native=id&&strlen(id)>=32&&mc7_display_plan();
        if(setenv("MC7_UW","0",1)||setenv("DM_VK_STRETCH","0",1)||
           setenv("DM_VK_PICTURE_ASPECT",native?"20:9":"16:9",1))
            return MC7_DISPLAY_HOST;
        return native?MC7_DISPLAY_NATIVE:MC7_DISPLAY_HOST;
    }
    if(mc7_w5_witcher(host)){
        const char *id=getenv("PN_BUILD_ID");
        const bool native=plan&&id&&strlen(id)>=32&&mc7_display_plan();
        const bool projected=!native&&mc7_witcher_wide();
        setenv("MC7_UW",projected?"1":"0",1);
        setenv("DM_VK_STRETCH","0",1);
        setenv("DM_VK_PICTURE_ASPECT",(native||projected)?"20:9":"16:9",1);
        return native?MC7_DISPLAY_NATIVE:projected?MC7_DISPLAY_SHADER:MC7_DISPLAY_HOST;
    }
    const char *aspect=getenv("DM_VK_PICTURE_ASPECT");
    if(aspect&&*aspect&&!mc7_display_20_9(aspect)&&strcmp(aspect,"16:9"))return MC7_DISPLAY_HOST;
    if(!mc7_display_20_9(aspect)&&setenv("DM_VK_PICTURE_ASPECT","20:9",1))return MC7_DISPLAY_HOST;
    const char *stretch=getenv("DM_VK_STRETCH");
    if(stretch&&strcmp(stretch,"0")&&setenv("DM_VK_STRETCH","0",1))return MC7_DISPLAY_HOST;
    if(plan||p1_title("/0100A250097F0000"))return MC7_DISPLAY_NATIVE;
    /* FC27's compute passes assume its native projection. A failed pack
     * check must not silently substitute the shader camera. */
    if(p1_title("/0100C49025D3E000")||mc7_fc27_build())return MC7_DISPLAY_FC;
    return MC7_DISPLAY_SHADER;
}
