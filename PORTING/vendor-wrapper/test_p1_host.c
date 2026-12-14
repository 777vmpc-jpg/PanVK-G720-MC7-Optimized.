/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include "mc7_p1_host.h"
int main(void){
    assert(setenv("DM_TEMP","/data/game/0100F2C0115B6000",1)==0);
    assert(p1_new_host("e446caefbb24"));
    assert(p1_new_host("ee7947e016f6"));
    assert(p1_new_host("663e598b3c93"));
    assert(!p40_fc_etc_host("663e598b3c93"));
    assert(p1_reviewed_host("21d8242068b9"));
    assert(!p1_reviewed_host("unreviewed"));
    assert(!p1_reviewed_host(NULL));
    assert(!p5_push_allowed("663e598b3c93",NULL));
    assert(!p5_push_allowed("unreviewed","1"));
    assert(!p40_push_requested("663e598b3c93",NULL));
    assert(p40_push_requested("663e598b3c93","1"));
    assert(setenv("DM_TEMP","/data/game/0100C49025D3E000/cache",1)==0);
    assert(p1_new_host("663e598b3c93"));
    assert(p40_fc_etc_host("663e598b3c93"));
    assert(!p40_fc_etc_host("21d8242068b9"));
    assert(!p40_fc_etc_host("ee7947e016f6"));
    assert(!p40_fc_etc_host(NULL));
    assert(!p40_push_requested("663e598b3c93",NULL));
    assert(p40_push_requested("663e598b3c93","1"));
    assert(!p40_push_requested("663e598b3c93","0"));
    assert(!p40_push_requested("663e598b3c93","2"));
    assert(!p40_push_requested("ee7947e016f6",NULL));
    assert(!p40_push_requested(NULL,NULL));
    assert(setenv("DM_TEMP","/data/game/0100F7E00C70E000",1)==0);
    assert(!p40_push_requested("663e598b3c93",NULL));
    assert(!p40_push_requested("663e598b3c93","1"));
    assert(setenv("DM_TEMP","/data/game/0100C49025D3E000x",1)==0);
    assert(!p1_new_host("663e598b3c93"));
    assert(!p40_fc_etc_host("663e598b3c93"));
    assert(unsetenv("DM_TEMP")==0);
    assert(!p1_new_host("663e598b3c93"));
    assert(!p40_push_requested("663e598b3c93",NULL));
    assert(!p40_fc_etc_host("663e598b3c93"));
    assert(p30_mali_package("dev.nxnative.peanutmali.gpt"));
    assert(p30_mali_package("dev.nxnative.peanutmali.mc7"));
    assert(p30_mc7_package("dev.nxnative.peanutmali.mc7"));
    assert(p30_mali_reviewed("89d89b63ae39"));
    assert(p30_mali_reviewed("89d89b63ae395dd6c7026756c9035d98166a74cf"));
    assert(p30_mali_reviewed("a42f0a17fb1a"));
    assert(!p30_mali_reviewed("663e598b3c93"));
    assert(p30_mali_package("dev.nxnative.peanutmali.gpt:game"));
    assert(p30_mali_package("dev.nxnative.peanutmali.lab"));
    assert(p30_mali_package("dev.nxnative.peanutmali.lab:renderer"));
    assert(!p30_mali_package("dev.nxnative.android.peanuts"));
    /* 118.40.84: every dev.nxnative.peanutmali.<name> package is a MaliPeanutGPT build (the prefix needs its dot: the bare name and look-alikes stay out) */
    assert(p30_mali_package("dev.nxnative.peanutmali.gpt.other"));
    assert(p30_mali_package("dev.nxnative.peanutmali.cp1:game"));
    assert(!p30_mali_package("dev.nxnative.peanutmali"));
    assert(!p30_mali_package("dev.nxnative.peanutmalix.gpt"));
    assert(p30_mali_reviewed("08647d5c")&&p30_mali_reviewed("ac0804e0")&&p30_mali_reviewed("d62c93af"));
    assert(!p30_mali_package("other.dev.nxnative.peanutmali.gpt"));
    assert(!p30_mali_package(NULL));
    assert(p30_mali_reviewed("723fe0b3e8f9"));
    assert(p30_mali_reviewed("723fe0b3e8f9f29fbc22143031ea562be8e27860"));
    assert(!p30_mali_reviewed("723fe0b3e8f9-other"));
    assert(!p1_reviewed_host("723fe0b3e8f9"));
    puts("P30 host revision, package boundary and profile separation tests passed");
    p1_mc7_host=true;
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(p40_fc_etc_host(NULL)&&p40_fc_etc_host("89abcdef0123")&&p1_new_host(NULL)&&p1_reviewed_host("89abcdef0123"));
    assert(!setenv("DM_TEMP","/data/game/0100F7E00C70E000",1));
    assert(p40_hogwarts_host("89abcdef0123")&&!p40_fc_etc_host("89abcdef0123"));
    p1_mc7_host=false;
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(p40_fc_etc_host("8d8214e74b60")&&!p1_new_host("8d8214e74b60"));
    assert(!p40_push_requested("8d8214e74b60","1"));
    assert(!setenv("DM_VK_CHUNK_PASS","150",1));
    assert(!setenv("DM_VK_PUSH_DESC","1",1));
    assert(mc7_114_alt_defaults("8d8214e74b60",1700));
    assert(!strcmp(getenv("DM_VK_CHUNK_PASS"),"0"));
    assert(!strcmp(getenv("DM_VK_PUSH_DESC"),"0"));
    assert(!strcmp(getenv("DM_VK_GPU_FLOOR_VIA"),"adpf"));
    assert(!strcmp(getenv("DM_VK_PSO_SLOTS"),"1"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(mc7_w5_witcher("8d8214e74b60"));
    assert(!mc7_w5_witcher("b1a76da6d0a9"));
    assert(mc7_114_alt_defaults("8d8214e74b60",3000));
    assert(!strcmp(getenv("MC7_TBUF_ATOMIC"),"0"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000x",1));
    assert(!mc7_114_alt_defaults("8d8214e74b60",3000));
    return 0;
}
