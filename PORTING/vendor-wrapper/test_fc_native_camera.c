/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_fc_native_camera.h"
#include "mc7_fc_console.h"
int main(void){
    unsetenv("DM_TEMP");unsetenv("DM_ASPECT_PLAN");unsetenv("DM_VK_PICTURE_ASPECT");
    unsetenv("DM_VK_STRETCH");unsetenv("MC7_FC_NATIVE_CAMERA");unsetenv("MC7_UW");
    setenv("DM_VK_DRIVER","/drivers/ordinary",1);
    assert(mc7_fc_camera_prepare()==0);
    assert(!getenv("DM_ASPECT_PLAN")&&!getenv("DM_VK_PICTURE_ASPECT")&&!getenv("DM_VK_STRETCH"));
    setenv("DM_VK_DRIVER","/drivers/FC27_NATIVE_CAMERA_P40.82_NC3_ID9/libvulkan_mc7_vendor.so",1);
    assert(mc7_fc_camera_prepare()==0);
    assert(!getenv("DM_ASPECT_PLAN")&&!getenv("DM_VK_PICTURE_ASPECT")&&!getenv("DM_VK_STRETCH"));
    setenv("DM_ASPECT_PLAN","user-native",1);
    setenv("DM_VK_PICTURE_ASPECT","16:9",1);
    setenv("DM_VK_STRETCH","0",1);
    assert(mc7_fc_camera_prepare()==0);
    assert(!strcmp(getenv("DM_ASPECT_PLAN"),"user-native"));
    assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"16:9"));
    assert(!strcmp(getenv("DM_VK_STRETCH"),"0"));
    puts("P245 native aspect: no camera/aspect injection; explicit host settings preserved: PASS");
    unsetenv("PN_BUILD_ID");unsetenv("DM_OPMODE");unsetenv("MC7_FC_DOCKED");
    assert(mc7_fc_console_prepare()==0&&!getenv("DM_OPMODE"));
    setenv("PN_BUILD_ID","0123456789abcdef0123456789abcdef",1);
    assert(mc7_fc_console_prepare()==0&&!getenv("DM_OPMODE"));
    setenv("PN_BUILD_ID","731ae9feaa0c8856",1);
    assert(mc7_fc_console_prepare()==0&&!getenv("DM_OPMODE"));
    puts("P86 FC27 console mode: no override for unrecognized builds: PASS");
    return 0;
}
