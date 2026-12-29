/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_display.h"

int main(void){
    unsetenv("MC7_AUTO_20_9");
    unsetenv("DM_VK_PICTURE_ASPECT");
    unsetenv("DM_VK_STRETCH");
    unsetenv("DM_ASPECT_PLAN");
    unsetenv("MC7_UW");
    unsetenv("DM_RES_SCALE");
    setenv("DM_TEMP","/t/0100C49025D3E000",1);
    setenv("DM_BUILD_COMMIT","8d8214e74b60",1);
    setenv("PN_BUILD_ID",MC7_FC_CAMERA_BUILD,1);
    assert(mc7_fc_camera_prepare()==0);
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST);
    assert(!getenv("DM_VK_PICTURE_ASPECT"));
    assert(!getenv("DM_ASPECT_PLAN"));
    assert(!getenv("MC7_UW"));
    assert(!getenv("DM_RES_SCALE"));
    assert(!getenv("DM_VK_STRETCH"));
    setenv("DM_VK_PICTURE_ASPECT","16:9",1);
    setenv("DM_VK_STRETCH","0",1);
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST);
    assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"16:9"));
    assert(!strcmp(getenv("DM_VK_STRETCH"),"0"));
    unsetenv("MC7_AUTO_20_9");
    assert(!mc7_display_enabled());
    puts("P245 native display defaults: no aspect/camera/stretch/scale injection; host settings preserved: PASS");
    return 0;
}
