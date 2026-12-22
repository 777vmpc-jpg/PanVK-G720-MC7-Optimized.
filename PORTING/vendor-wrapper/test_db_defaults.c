/* SPDX-License-Identifier: GPL-3.0-or-later */
/* 118.40.141: the host switches the bridge sets for Sparking! ZERO, FC 27 and Hogwarts Legacy (mc7_peanut_gpt.h). */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_p1_host.h"
#include "mc7_peanut_gpt.h"
static void reset(const char *temp){
    assert(!unsetenv("DM_VK_TBUF_GW"));
    assert(!unsetenv("DM_VK_SB_GW"));
    assert(!unsetenv("MC7_TBUF_GW"));
    assert(!setenv("DM_TEMP",temp,1));
}
int main(void){
    /* Sparking! ZERO: 114 CPU snapshots and no forced SSBO writeback. */
    reset("/t/010035F022078000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0"));
    assert(!getenv("DM_VK_SB_GW"));
    /* the user's value wins both ways */
    reset("/t/010035F022078000");
    assert(!setenv("MC7_TBUF_GW","0",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0"));
    assert(!getenv("DM_VK_SB_GW"));
    reset("/t/010035F022078000");
    assert(!setenv("MC7_TBUF_GW","1",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"1")&&!strcmp(getenv("DM_VK_SB_GW"),"1"));
    reset("/t/010035F022078000");
    assert(!setenv("DM_VK_SB_GW","0",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_SB_GW"),"0"));
    /* FC 27 keeps 0 (its crowd tables), Hogwarts 1, and neither gets SB_GW from here */
    reset("/t/0100C49025D3E000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0")&&!getenv("DM_VK_SB_GW"));
    reset("/t/0100F7E00C70E000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"1")&&!getenv("DM_VK_SB_GW"));
    /* any other title: 0 as before */
    reset("/t/01003D100E9C6000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0")&&!getenv("DM_VK_SB_GW"));
    /* Test actual readiness ordering, not only the isolated TBUF policy. */
    reset("/t/010035F022078000");
    assert(!unsetenv("MC7_NAN_BITS")&&!unsetenv("MC7_NAN_KEEP"));
    mc7_peanut_gpt_apply_defaults(false);
    assert(mc7_cv6_performance("b208b0cc8ca4"));
    assert(!strcmp(getenv("MC7_NAN_KEEP"),"0")&&!strcmp(getenv("MC7_NAN_BITS"),"0"));
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0")&&!getenv("DM_VK_SB_GW"));
    assert(mc7_db114()&&mc7_cv2_texture_profile("b208b0cc8ca4"));
    assert(!setenv("MC7_DB_TEX114","1",1)&&!mc7_cv2_texture_profile("b208b0cc8ca4")&&!unsetenv("MC7_DB_TEX114"));
    assert(!p63_etc_title_host("b208b0cc8ca4")&&!p64_guard_title_host("b208b0cc8ca4"));
    assert(!setenv("MC7_NAN_KEEP","1",1)&&!setenv("MC7_NAN_BITS","1",1));
    assert(mc7_cv6_performance("b208b0cc8ca4"));
    assert(!strcmp(getenv("MC7_NAN_KEEP"),"1")&&!strcmp(getenv("MC7_NAN_BITS"),"1"));
    reset("/t/0100C49025D3E000");
    assert(!mc7_db114()&&mc7_cv2_texture_profile("b208b0cc8ca4"));
    assert(p63_etc_title_host("b208b0cc8ca4")&&!p64_guard_title_host("b208b0cc8ca4"));
    reset("/t/0100F7E00C70E000");
    assert(mc7_cv2_texture_profile("b208b0cc8ca4")&&p64_guard_title_host("b208b0cc8ca4"));
    reset("/t/010035F022078000");
    assert(!unsetenv("MC7_TRUNC_OPT")&&!unsetenv("DM_VK_ENC_BATCH")&&!unsetenv("DM_VK_CHUNK"));
    assert(!mc7_p92_db_defaults("unreviewed",3000));
    assert(!getenv("MC7_TRUNC_OPT")&&!getenv("DM_VK_ENC_BATCH")&&!getenv("DM_VK_CHUNK"));
    assert(!setenv("DM_MEM_FILEBACK_KINDS","shader,texture",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(mc7_p92_db_defaults("b208b0cc8ca4",3000));
    assert(!strcmp(getenv("MC7_TRUNC_OPT"),"0"));
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"1")&&!strcmp(getenv("DM_VK_SB_GW"),"1"));
    assert(!strcmp(getenv("DM_MEM_FILEBACK_KINDS"),"shader"));
    assert(!strcmp(getenv("DM_VK_CHUNK"),"256")&&!strcmp(getenv("DM_VK_ENC_BATCH"),"4096"));
    assert(!strcmp(getenv("DM_VK_UPLOAD_MT"),"4")&&!strcmp(getenv("DM_VK_UPLOAD_MT_MIN"),"131072"));
    reset("/t/010035F022078000");
    assert(!setenv("MC7_TBUF_GW","0",1));
    assert(!setenv("DM_MEM_FILEBACK_KINDS","shader,texture",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!setenv("MC7_TRUNC_OPT","1",1)&&!setenv("DM_VK_ENC_BATCH","8192",1)&&!setenv("DM_VK_CHUNK","512",1));
    assert(mc7_p92_db_defaults("b208b0cc8ca4",1000));
    assert(!strcmp(getenv("MC7_TRUNC_OPT"),"1")&&!strcmp(getenv("DM_VK_ENC_BATCH"),"8192")&&!strcmp(getenv("DM_VK_CHUNK"),"512"));
    assert(!unsetenv("MC7_TRUNC_OPT")&&!unsetenv("DM_VK_ENC_BATCH")&&!unsetenv("DM_VK_CHUNK"));
    assert(!strcmp(getenv("DM_MEM_FILEBACK_KINDS"),"shader,texture"));
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0")&&!getenv("DM_VK_SB_GW"));
    reset("/t/0100C49025D3E000");
    assert(!mc7_p92_db_defaults("b208b0cc8ca4",4000));
    /* Reproduce a late defaults call after P92, the reverse order,
     * and the title-readiness pass before the first Vulkan draw. */
    assert(!setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1));
    reset("/t/010035F022078000");
    assert(!setenv("DM_VK_PSO_ASYNC","2",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"1")&&!strcmp(getenv("DM_VK_SB_GW"),"1"));
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"0"));
    assert(mc7_p92_db_defaults("b208b0cc8ca4",3000));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"1")&&!strcmp(getenv("DM_VK_SB_GW"),"1"));
    reset("/t/010035F022078000");
    assert(!setenv("MC7_TBUF_GW","0",1));
    assert(mc7_p92_db_defaults("b208b0cc8ca4",2300));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0")&&!getenv("DM_VK_SB_GW"));
    reset("/t/010035F022078000");
    assert(!setenv("MC7_DB_P92","0",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0")&&!getenv("DM_VK_SB_GW"));
    assert(!unsetenv("MC7_DB_P92"));
    /* CP3.1 native host capability scope and explicit override behavior. */
    const char *mali_only[]={"DM_VK_MALI_STAGING","DM_VK_MALI_HOST_CACHED",
        "DM_VK_MALI_TBUF_GPU_SYNC","DM_VK_MALI_PASS_DUP_NULL","DM_VK_MALI_BC_ALIAS",
        "DM_VK_MALI_BC_DECODE","DM_VK_MALI_TEX_OUTPUT"};
    for(size_t j=0;j<sizeof(mali_only)/sizeof(*mali_only);j++)unsetenv(mali_only[j]);
    unsetenv("DM_VK_DISPATCH_ORDER");
    assert(!setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1));
    reset("/t/0100C49025D3E000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!getenv("DM_VK_DISPATCH_ORDER"));
    reset("/t/0100F7E00C70E000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_DISPATCH_ORDER"),"0"));
    for(size_t j=0;j<sizeof(mali_only)/sizeof(*mali_only);j++)assert(!getenv(mali_only[j]));
    unsetenv("DM_VK_PREWARM");unsetenv("DM_VK_PSO_PREP_THREADS");
    assert(mc7_alt021_start("b208b0cc8ca4",2900));
    assert(!strcmp(getenv("DM_VK_PREWARM"),"1")&&!strcmp(getenv("DM_VK_PSO_PREP_THREADS"),"1"));
    assert(!setenv("DM_VK_PREWARM","0",1)&&!setenv("DM_VK_PSO_PREP_THREADS","0",1));
    assert(mc7_alt021_start("b208b0cc8ca4",2900));
    assert(!strcmp(getenv("DM_VK_PREWARM"),"0")&&!strcmp(getenv("DM_VK_PSO_PREP_THREADS"),"0"));
    assert(!setenv("DM_VK_DISPATCH_ORDER","1",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_DISPATCH_ORDER"),"1"));
    unsetenv("DM_VK_DISPATCH_ORDER");
    assert(!setenv("DM_BUILD_COMMIT","unknown",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!getenv("DM_VK_DISPATCH_ORDER"));
    assert(!mc7_cp31_fork_defaults("5fda9d8bed6d-local"));
    assert(!p30_mali_reviewed("5fda9d8bed6d"));
    assert(p30_mali_package("dev.nxnative.peanutmali.bridge.test:game"));
    assert(mc7_cp31_fork_defaults("5fda9d8bed6dd55695247ba9905790e032c0f125"));
    assert(!strcmp(getenv("DM_VK_MALI_TBUF_GPU_SYNC"),"1"));
    assert(!strcmp(getenv("DM_VK_DISPATCH_ORDER"),"0"));
    assert(!setenv("DM_VK_MALI_TBUF_GPU_SYNC","0",1));
    assert(mc7_cp31_fork_defaults("5fda9d8bed6d"));
    assert(!strcmp(getenv("DM_VK_MALI_TBUF_GPU_SYNC"),"0"));
    for(size_t j=0;j<sizeof(mali_only)/sizeof(*mali_only);j++)unsetenv(mali_only[j]);
    unsetenv("DM_VK_DISPATCH_ORDER");
    reset("/t/010035F022078000");
    assert(mc7_cp31_fork_defaults("5fda9d8bed6d"));
    assert(!getenv("DM_VK_DISPATCH_ORDER")&&!getenv("DM_VK_MALI_TBUF_GPU_SYNC"));
    assert(!getenv("DM_VK_MALI_STAGING"));  /* retain fork auto-selection */
    puts("118.40.145 Sparking! ZERO / FC 27 / Hogwarts texel-buffer write-back defaults PASS");
    return 0;
}
