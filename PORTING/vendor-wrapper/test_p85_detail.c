/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include "mc7_p1_host.h"
static void reset(const char *title){
    assert(!setenv("DM_TEMP",title,1));
    assert(!setenv("DM_VK_INSTANCE","1",1));
    assert(!setenv("DM_VK_TEX_SOFT","1",1));
    assert(!setenv("DM_RES_SCALE","1",1));
    assert(!unsetenv("MC7_DB_SCALE")&&!unsetenv("MC7_FULL_DETAIL")&&!unsetenv("MC7_FC_INSTANCE"));
}
int main(void){
    const char *host="b208b0cc8ca4";
    reset("/t/0100C49025D3E000");
    assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_INSTANCE"),"0"));
    assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"0")&&!strcmp(getenv("DM_RES_SCALE"),"1"));
    assert(!setenv("MC7_FC_INSTANCE","1",1));assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_INSTANCE"),"1"));
    reset("/t/010035F022078000");
    assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_RES_SCALE"),"1.25")&&!strcmp(getenv("DM_VK_TEX_SOFT"),"0"));
    assert(!strcmp(getenv("DM_VK_INSTANCE"),"1"));
    assert(!setenv("DM_RES_SCALE","1.5",1));assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_RES_SCALE"),"1.5"));
    assert(!setenv("MC7_DB_SCALE","1",1));assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_RES_SCALE"),"1"));
    reset("/t/010035F022078000");assert(!setenv("MC7_FULL_DETAIL","0",1));assert(mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"1")&&!strcmp(getenv("DM_RES_SCALE"),"1"));
    reset("/t/01003D100E9C6000");assert(!mc7_p85_detail(host));assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"1"));
    reset("/t/0100C49025D3E000");assert(!mc7_p85_detail("unreviewed"));assert(!strcmp(getenv("DM_VK_INSTANCE"),"1"));
    puts("P85 title/host quality defaults PASS");
    return 0;
}
