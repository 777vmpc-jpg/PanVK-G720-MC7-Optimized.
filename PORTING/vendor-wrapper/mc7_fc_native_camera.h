/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC27 F570: prepare the user-verified native aspect plan during the
 * Peanuts readiness HAL open, before host_preload/load_modules.
 * Dedicated package only, no binary writes or loader hooks.
 */
#pragma once
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdbool.h>
#define MC7_FC_CAMERA_MARKER "FC27_NATIVE_CAMERA"
#define MC7_FC_CAMERA_BUILD "464512b32a94dd3b6517a5b5d711d0d0"
static const char mc7_fc_camera_plan[]="464512b32a94dd3b6517a5b5d711d0d0,ratio_fmov,m0x9969014,2a7340bd;464512b32a94dd3b6517a5b5d711d0d0,ratio_movz,m0x9969028,28c79152;464512b32a94dd3b6517a5b5d711d0d0,ratio_movk,m0x996902c,68fca772;464512b32a94dd3b6517a5b5d711d0d0,ratio_movz,m0x9969044,28c79152;464512b32a94dd3b6517a5b5d711d0d0,ratio_movk,m0x9969048,68fca772";
/* 118.40.95: the one package also selects the plan from the game's own build
 * line (PN_BUILD_ID, part of the readiness environment): only FC 27's main
 * build 464512b32a94dd3b6517a5b5d711d0d0, whose rows the plan holds. */
static inline bool mc7_fc_camera_build(void){
    const char *b=getenv("PN_BUILD_ID");
    return b&&strlen(b)>=32&&!strncasecmp(b,"464512b32a94dd3b6517a5b5d711d0d0",32);
}
static inline bool mc7_fc_camera_selected(void){
    if(mc7_fc_camera_build())return true;
    const char *p=getenv("DM_VK_DRIVER");
    if(!p)return false;
    /* DriverZip.safe caps the installed folder at 64 characters.
     * The new short package puts its marker first. Also accept the old
     * NC1 name as truncated by that exact importer, not arbitrary prefixes.
     * Compare the directory component for a direct .so path too. */
    const char *end=p+strlen(p);
    while(end>p&&end[-1]=='/')--end;
    const char *s=end;
    while(s>p&&s[-1]!='/')--s;
    if((size_t)(end-s)>=3&&!memcmp(end-3,".so",3)){
        if(s==p)return false;
        end=s-1;s=end;
        while(s>p&&s[-1]!='/')--s;
    }
    static const char legacy[]="MC7_Mali_Vendor_HAL_Bridge_R118_P40.82_NC1_ID9_FC27_NATIVE_CAMER";
    const size_t n=(size_t)(end-s),m=sizeof(MC7_FC_CAMERA_MARKER)-1;
    return (n>=m&&!memcmp(s,MC7_FC_CAMERA_MARKER,m)&&(n==m||s[m]=='_'||s[m]=='-'))
        || (n==sizeof(legacy)-1&&!memcmp(s,legacy,n));
}
static inline bool mc7_fc_camera_enabled(void){
    const char *e=getenv("MC7_FC_NATIVE_CAMERA");
    return !e||strcmp(e,"0");
}
static inline bool mc7_fc_camera_plan_active(void){
    const char *p=getenv("DM_ASPECT_PLAN");
    if(!p||!*p)return false;
    if(!strcmp(p,mc7_fc_camera_plan))return true;
    /* P67 (118.40.121, mc7_fc_camera_scan.h): the same rows found for
     * another main build, kept beside the plan at readiness */
    const char *s=getenv("MC7_FC_CAMERA_ROWS");
    return s&&*s&&!strcmp(p,s);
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
        if(setenv("MC7_UW","0",0)||setenv("DM_VK_STRETCH","0",0))return -3;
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
    /* Same four settings as the confirmed manual profile; retain explicit
     * launcher preferences, and the dedicated package always bypasses UW. */
    if(setenv("MC7_UW","0",0)||setenv("DM_VK_STRETCH","0",0))return -3;
    return 1;
}
