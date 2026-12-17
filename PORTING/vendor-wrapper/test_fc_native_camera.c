/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_fc_native_camera.h"
#include "mc7_fc_console.h"
int main(int argc,char **argv){
    unsetenv("DM_TEMP");unsetenv("DM_ASPECT_PLAN");unsetenv("DM_VK_PICTURE_ASPECT");unsetenv("DM_VK_STRETCH");unsetenv("MC7_FC_NATIVE_CAMERA");unsetenv("MC7_UW");
    setenv("DM_VK_DRIVER","/drivers/ordinary",1);
    assert(mc7_fc_camera_prepare()==0&&!getenv("DM_ASPECT_PLAN"));
    setenv("DM_VK_DRIVER","/drivers/MC7_Mali_Vendor_HAL_Bridge_R118_P40.82_NC1_ID9_FC27_NATIVE_CAMER",1);
    assert(mc7_fc_camera_selected());
    setenv("DM_VK_DRIVER","/drivers/FC27_NATIVE_CAMERA_P40.82_NC3_ID9/libvulkan_mc7_vendor.so",1);
    assert(mc7_fc_camera_selected());
    setenv("DM_VK_DRIVER","/drivers/FC27_NATIVE_CAMERA_P40.82_NC3_ID9/",1);
    assert(mc7_fc_camera_selected());
    setenv("DM_VK_DRIVER",argc>1?argv[1]:"/drivers/FC27_NATIVE_CAMERA_P40.82_NC3_ID9",1);
    assert(mc7_fc_camera_prepare()==1);
    assert(mc7_fc_camera_plan_active()&&!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9")&&!strcmp(getenv("DM_VK_STRETCH"),"0")&&!strcmp(getenv("MC7_UW"),"0"));
    assert(mc7_fc_camera_prepare()==2);
    setenv("DM_ASPECT_PLAN","custom",1);
    assert(mc7_fc_camera_prepare()==2&&!strcmp(getenv("DM_ASPECT_PLAN"),"custom"));
    unsetenv("DM_ASPECT_PLAN");setenv("DM_VK_PICTURE_ASPECT","21:9",1);
    assert(mc7_fc_camera_prepare()==-2&&!getenv("DM_ASPECT_PLAN"));
    unsetenv("DM_VK_PICTURE_ASPECT");setenv("DM_TEMP","/t/0100C49025D3E000",1);
    assert(mc7_fc_camera_prepare()==-1&&!getenv("DM_ASPECT_PLAN"));
    unsetenv("DM_TEMP");setenv("MC7_FC_NATIVE_CAMERA","0",1);
    assert(mc7_fc_camera_prepare()==0&&!getenv("DM_ASPECT_PLAN"));
    puts("FC27 native camera preparation, selection, explicit settings, late and disabled guards: PASS");
    /* P65 (118.40.118): handheld at readiness for the FC 27 builds only, the launcher's mode kept */
    unsetenv("PN_BUILD_ID");unsetenv("DM_OPMODE");unsetenv("MC7_FC_DOCKED");
    assert(mc7_fc_console_prepare()==0&&!getenv("DM_OPMODE"));
    setenv("PN_BUILD_ID","0123456789abcdef0123456789abcdef",1);
    assert(mc7_fc_console_prepare()==0&&!getenv("DM_OPMODE"));
    setenv("PN_BUILD_ID","731ae9feaa0c8856",1);   /* too short to be a build */
    assert(mc7_fc_console_prepare()==0&&!getenv("DM_OPMODE"));
    setenv("PN_BUILD_ID","731AE9FEAA0C8856657F5123951CF2D2",1);
    assert(mc7_fc_console_prepare()==1&&!strcmp(getenv("DM_OPMODE"),"0"));
    unsetenv("DM_OPMODE");setenv("MC7_FC_DOCKED","1",1);
    assert(mc7_fc_console_prepare()==3&&!getenv("DM_OPMODE"));
    setenv("MC7_FC_DOCKED","0",1);
    assert(mc7_fc_console_prepare()==1&&!strcmp(getenv("DM_OPMODE"),"0"));
    assert(mc7_fc_console_prepare()==2&&!strcmp(getenv("DM_OPMODE"),"0"));
    setenv("DM_OPMODE","1",1);
    assert(mc7_fc_console_prepare()==2&&!strcmp(getenv("DM_OPMODE"),"1"));
    unsetenv("DM_OPMODE");unsetenv("MC7_FC_DOCKED");
    setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);
    assert(mc7_fc_console_prepare()==1&&!strcmp(getenv("DM_OPMODE"),"0"));
    unsetenv("DM_OPMODE");setenv("PN_BUILD_ID","464512b32a94dd3b6517a5b5d711d0d0",1);setenv("MC7_FC_DOCKED","1",1);
    assert(mc7_fc_console_prepare()==3&&!getenv("DM_OPMODE"));
    setenv("MC7_FC_DOCKED","0",1);
    assert(mc7_fc_console_prepare()==1&&!strcmp(getenv("DM_OPMODE"),"0"));
    puts("P65 FC 27 console mode: handheld for its builds, launcher's mode kept, MC7_FC_DOCKED: PASS");
    return 0;
}
