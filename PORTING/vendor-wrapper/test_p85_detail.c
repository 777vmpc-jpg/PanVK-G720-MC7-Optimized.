/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include "mc7_p1_host.h"
#include "mc7_fc_console.h"
static void reset(const char *title){
    assert(!setenv("DM_TEMP",title,1));
    assert(!setenv("DM_VK_INSTANCE","1",1));
    assert(!setenv("DM_VK_TEX_SOFT","1",1));
    assert(!setenv("DM_RES_SCALE","1",1));
    assert(!unsetenv("DM_OPMODE")&&!unsetenv("MC7_FULL_DETAIL")&&!unsetenv("MC7_FC_INSTANCE"));
}
int main(void){
    const char *host="b208b0cc8ca4";
    reset("/t/0100C49025D3E000");
    assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_INSTANCE"),"1"));
    assert(!unsetenv("DM_VK_INSTANCE"));assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_INSTANCE"),"0"));
    assert(!setenv("DM_VK_INSTANCE","1",1));
    assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"0")&&!strcmp(getenv("DM_RES_SCALE"),"1"));
    assert(!setenv("MC7_FC_INSTANCE","1",1));assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_INSTANCE"),"1"));
    reset("/t/010035F022078000");
    assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_RES_SCALE"),"1")&&!strcmp(getenv("DM_VK_TEX_SOFT"),"0"));
    assert(!strcmp(getenv("DM_VK_INSTANCE"),"1"));
    assert(!setenv("DM_RES_SCALE","1.5",1));assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_RES_SCALE"),"1.5"));
    assert(mc7_p86_resolution(host));assert(!strcmp(getenv("DM_RES_SCALE"),"1")&&!strcmp(getenv("DM_OPMODE"),"1"));
    assert(!setenv("DM_OPMODE","0",1)&&!setenv("DM_RES_SCALE","0.75",1));
    assert(mc7_p86_resolution(host));assert(!strcmp(getenv("DM_RES_SCALE"),"1")&&!strcmp(getenv("DM_OPMODE"),"0"));
    reset("/t/010035F022078000");assert(!setenv("MC7_FULL_DETAIL","0",1));assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"1")&&!strcmp(getenv("DM_RES_SCALE"),"1"));
    reset("/t/01003D100E9C6000");assert(!mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"1"));
    reset("/t/0100C49025D3E000");assert(!mc7_p85_detail("unreviewed"));assert(!strcmp(getenv("DM_VK_INSTANCE"),"1"));
    reset("/t/0100C49025D3E000");assert(mc7_p86_resolution(host));assert(!strcmp(getenv("DM_OPMODE"),"1"));
    reset("/t/0100000000000001");assert(!setenv("DM_RES_SCALE","2",1));assert(mc7_p86_resolution(host));assert(!strcmp(getenv("DM_RES_SCALE"),"1")&&!getenv("DM_OPMODE"));
    reset("/t/0100000000000001");assert(!setenv("DM_RES_SCALE","2",1));assert(!mc7_p86_resolution("unreviewed"));assert(!strcmp(getenv("DM_RES_SCALE"),"2")&&!getenv("DM_OPMODE"));
    reset("/t/0100C49025D3E000");assert(!setenv("PN_BUILD_ID","731ae9feaa0c8856657f5123951cf2d2",1));
    assert(mc7_fc_console_prepare()==4&&!strcmp(getenv("DM_OPMODE"),"1"));
    assert(!setenv("DM_OPMODE","0",1));assert(mc7_fc_console_prepare()==2&&!strcmp(getenv("DM_OPMODE"),"0"));
    puts("P85 detail and P86 universal native 1x / app mode PASS");
    return 0;
}
