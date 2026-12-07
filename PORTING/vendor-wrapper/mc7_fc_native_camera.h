/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC27 F570: prepare the user-verified native aspect plan during the
 * Peanuts readiness HAL open, before host_preload/load_modules.
 * Dedicated package only, no binary writes or loader hooks.
 */
#pragma once
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#define MC7_FC_CAMERA_MARKER "FC27_NATIVE_CAMERA"
#define MC7_FC_CAMERA_BUILD "464512b32a94dd3b6517a5b5d711d0d0"
static const char mc7_fc_camera_plan[]="464512b32a94dd3b6517a5b5d711d0d0,ratio_fmov,m0x9969014,2a7340bd;464512b32a94dd3b6517a5b5d711d0d0,ratio_movz,m0x9969028,28c79152;464512b32a94dd3b6517a5b5d711d0d0,ratio_movk,m0x996902c,68fca772;464512b32a94dd3b6517a5b5d711d0d0,ratio_movz,m0x9969044,28c79152;464512b32a94dd3b6517a5b5d711d0d0,ratio_movk,m0x9969048,68fca772";
static inline bool mc7_fc_camera_selected(void){
    const char *p=getenv("DM_VK_DRIVER");
    if(!p)return false;
    const char *s=strrchr(p,'/');
    return strstr(s?s+1:p,MC7_FC_CAMERA_MARKER)!=NULL;
}
static inline bool mc7_fc_camera_enabled(void){
    const char *e=getenv("MC7_FC_NATIVE_CAMERA");
    return !e||strcmp(e,"0");
}
static inline bool mc7_fc_camera_plan_active(void){
    const char *p=getenv("DM_ASPECT_PLAN");
    return p&&strcmp(p,mc7_fc_camera_plan)==0;
}
/* Return states: 0 not selected, 1 prepared, 2 explicit plan kept,
 * -1 late (no attempt to patch already sealed code), -2 conflicting aspect,
 * -3 environment failure. The launcher's final env may override defaults.
 */
static inline int mc7_fc_camera_prepare(void){
    if(!mc7_fc_camera_selected()||!mc7_fc_camera_enabled())return 0;
    const char *temp=getenv("DM_TEMP");
    if(temp&&*temp)return -1;
    const char *old=getenv("DM_ASPECT_PLAN"),*aspect=getenv("DM_VK_PICTURE_ASPECT");
    if(old&&*old){
        if(!mc7_fc_camera_plan_active())return 2;
        if(!aspect||!*aspect){if(setenv("DM_VK_PICTURE_ASPECT","20:9",1))return -3;}
        return 2;
    }
    if(aspect&&*aspect&&strcmp(aspect,"20:9"))return -2;
    /* Set aspect first, then the checked-build plan. On failure restore the
     * previous aspect state (empty and absent are equivalent to the loader). */
    const bool had_empty=aspect!=NULL,had_aspect=aspect&&*aspect;
    if(!had_aspect&&setenv("DM_VK_PICTURE_ASPECT","20:9",1))return -3;
    if(setenv("DM_ASPECT_PLAN",mc7_fc_camera_plan,1)){
        if(!had_aspect){if(had_empty)(void)setenv("DM_VK_PICTURE_ASPECT","",1);else (void)unsetenv("DM_VK_PICTURE_ASPECT");}
        return -3;
    }
    /* Do not override explicit display preferences; Fit is recommended. */
    if(!getenv("DM_VK_STRETCH"))(void)setenv("DM_VK_STRETCH","0",0);
    return 1;
}
