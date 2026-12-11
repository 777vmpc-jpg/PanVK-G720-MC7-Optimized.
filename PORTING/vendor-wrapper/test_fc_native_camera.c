/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_fc_native_camera.h"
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
    return 0;
}
