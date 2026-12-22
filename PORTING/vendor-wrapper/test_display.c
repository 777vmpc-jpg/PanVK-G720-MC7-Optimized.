/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include "mc7_display.h"

int main(void){
    const char *host="8d8214e74b60",*old="24f42e1b109d";
    const char *tw="4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000000";
    assert(p1_host_021(host)&&!p1_host_021(old)&&!p1_host_021(NULL));
    assert(!p1_host_021("8d8214e74b601")&&!p1_host_021("8d8214e74b6"));
    assert(!p1_is_0111(host)&&!p1_is_0111_exact(host));
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST);
    assert(!getenv("DM_VK_PICTURE_ASPECT"));
    setenv("DM_BUILD_COMMIT",host,1);
    setenv("DM_TEMP","/t/01003D100E9C6000",1);
    setenv("PN_BUILD_ID","00000000000000000000000000000000",1);
    setenv("DM_VK_STRETCH","1",1);
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST&&!getenv("DM_VK_PICTURE_ASPECT"));
    assert(!strcmp(getenv("DM_VK_STRETCH"),"1"));
    setenv("MC7_AUTO_20_9","1",1);
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST);
    assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"16:9")&&!strcmp(getenv("MC7_UW"),"0"));
    setenv("PN_BUILD_ID",tw,1);
    assert(mc7_display_prepare()==MC7_DISPLAY_SHADER);
    assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9")&&!strcmp(getenv("MC7_UW"),"1"));
    setenv("DM_ASPECT_PLAN","4bc4a8a814fd46a4831b3aa8e689886b,ratio_f32,m0x0,00000000",1);
    assert(mc7_display_prepare()==MC7_DISPLAY_NATIVE);
    assert(!strcmp(getenv("MC7_UW"),"0"));
    unsetenv("DM_ASPECT_PLAN");
    unsetenv("MC7_UW");
    assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9"));
    assert(!strcmp(getenv("DM_VK_STRETCH"),"0")&&!getenv("DM_RES_SCALE"));
    setenv("DM_TEMP","/t/0100C49025D3E000",1);
    setenv("PN_BUILD_ID",MC7_FC_BUILD_655360,1);
    assert(p40_fc_etc_host(host)&&!p1_reviewed_host(host)&&p63_etc_title_host(host));
    assert(!p64_guard_title_host(host)&&mc7_fc27_docked_655360(host,MC7_FC_BUILD_655360,NULL));
    assert(mc7_display_prepare()==MC7_DISPLAY_FC);
    unsetenv("DM_TEMP");unsetenv("DM_BUILD_COMMIT");unsetenv("DM_VK_PICTURE_ASPECT");
    setenv("PN_BUILD_ID",MC7_FC_CAMERA_BUILD,1);
    assert(mc7_display_prepare()==MC7_DISPLAY_NATIVE&&mc7_fc_camera_prepare()==1);
    assert(mc7_fc_camera_plan_active()&&!strcmp(getenv("DM_ASPECT_PLAN"),mc7_fc_camera_plan));
    assert(mc7_display_prepare()==MC7_DISPLAY_NATIVE);
    assert(!strcmp(getenv("DM_ASPECT_PLAN"),mc7_fc_camera_plan)&&!strcmp(getenv("MC7_UW"),"0"));
    unsetenv("MC7_UW");unsetenv("DM_ASPECT_PLAN");unsetenv("PN_BUILD_ID");
    setenv("DM_TEMP","/t/0100A250097F0000",1);setenv("DM_BUILD_COMMIT",host,1);
    assert(mc7_display_prepare()==MC7_DISPLAY_NATIVE);
    setenv("DM_TEMP","/t/0100000000010000",1);
    setenv("DM_ASPECT_PLAN","b424be150a8e7d78701cbe7a439d9ebf,ratio_f32,m0xe9ad94,398ee33f",1);
    setenv("PN_BUILD_ID","B424BE150A8E7D78701CBE7A439D9EBF",1);
    assert(mc7_display_prepare()==MC7_DISPLAY_NATIVE);
    setenv("PN_BUILD_ID",tw,1);
    assert(mc7_display_prepare()==MC7_DISPLAY_SHADER);
    unsetenv("DM_ASPECT_PLAN");
    setenv("DM_VK_PICTURE_ASPECT","4:3",1);
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST&&!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"4:3"));
    unsetenv("DM_VK_PICTURE_ASPECT");
    setenv("DM_BUILD_COMMIT","ffffffffffff",1);
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST&&!getenv("DM_VK_PICTURE_ASPECT"));
    setenv("DM_BUILD_COMMIT",old,1);
    setenv("MC7_AUTO_20_9","0",1);
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST&&!getenv("DM_VK_PICTURE_ASPECT"));
    unsetenv("MC7_AUTO_20_9");
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST);
    assert(mc7_display_20_9("2400:1080")&&!mc7_display_20_9("20:9x"));
    /* 165: restore automatic 148 20:9 only for b208 FC. */
    setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1);
    setenv("DM_TEMP","/t/0100C49025D3E000",1);
    setenv("PN_BUILD_ID",MC7_FC_BUILD_655360,1);
    assert(mc7_fc148_title()&&mc7_display_enabled());
    assert(mc7_display_prepare()==MC7_DISPLAY_FC);
    assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9"));
    setenv("MC7_AUTO_20_9","0",1);
    assert(!mc7_display_enabled());
    unsetenv("MC7_AUTO_20_9");unsetenv("DM_VK_PICTURE_ASPECT");
    setenv("DM_TEMP","/t/010035F022078000",1);
    assert(!mc7_fc148_title()&&!mc7_display_enabled());
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST);
    setenv("DM_TEMP","/t/0100C49025D3E000.bad",1);
    assert(!mc7_fc148_title()&&!mc7_display_enabled());
    assert(!mc7_fc148_profile("24ce8a91a101","/t/0100C49025D3E000"));
    unsetenv("DM_TEMP");unsetenv("PN_BUILD_ID");
    setenv("DM_FPS_LOCK_ROWS",MC7_FC_BUILD_655360 ",fps_f64,0xda67198/0x8,2,0,60",1);
    assert(mc7_display_enabled());
    assert(mc7_display_prepare()==MC7_DISPLAY_HOST); /* await validated plan */
    setenv("DM_TEMP","/t/0100F7E00C70E000",1);
    assert(!mc7_display_enabled());
    unsetenv("DM_FPS_LOCK_ROWS");unsetenv("DM_TEMP");
    assert(!mc7_display_enabled());
    puts("0.2.0 / 0.2.1 display, native FC27, shader fallback PASS");
}
