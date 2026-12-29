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
    assert(!setenv("DM_MEM_FILEBACK_KINDS","shader,texture",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(mc7_p92_db_defaults("b208b0cc8ca4",3000));
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"1")&&!strcmp(getenv("DM_VK_SB_GW"),"1"));
    assert(!strcmp(getenv("DM_MEM_FILEBACK"),"0"));                 /* P164: no pool goes to a file ... */
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_MEM_FILEBACK"),"0"));                 /* ... and a later call for the defaults leaves it so */
    assert(!unsetenv("DM_MEM_FILEBACK")&&!unsetenv("DM_MEM_FILEBACK_KINDS")&&mc7_p92_db_defaults("b208b0cc8ca4",1000));
    assert(!strcmp(getenv("DM_MEM_FILEBACK"),"0"));                 /* little memory, no RAM saver: the same */
    assert(!unsetenv("DM_MEM_FILEBACK")&&!setenv("MC7_DB_FILEBACK_KINDS","shader",1)&&mc7_p92_db_defaults("b208b0cc8ca4",3000));
    assert(!getenv("DM_MEM_FILEBACK")&&!strcmp(getenv("DM_MEM_FILEBACK_KINDS"),"shader")&&!unsetenv("MC7_DB_FILEBACK_KINDS"));   /* asked for: as before 223 */
    assert(!strcmp(getenv("DM_VK_CHUNK"),"128")&&!strcmp(getenv("DM_VK_ENC_BATCH"),"4096")&&!strcmp(getenv("MC7_TRUNC_OPT"),"0"));
    assert(!strcmp(getenv("DM_VK_UPLOAD_MT"),"4")&&!strcmp(getenv("DM_VK_UPLOAD_MT_MIN"),"131072"));
    reset("/t/010035F022078000");
    assert(!setenv("MC7_TBUF_GW","0",1));
    assert(!setenv("DM_MEM_FILEBACK_KINDS","shader,texture",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(mc7_p92_db_defaults("b208b0cc8ca4",1000));
    assert(!strcmp(getenv("DM_MEM_FILEBACK_KINDS"),"texture"));     /* little memory with the RAM saver: big texture pools only */
    assert(!getenv("DM_MEM_FILEBACK")||strcmp(getenv("DM_MEM_FILEBACK"),"0"));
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
    /* 187: the fork's own memory switches are not set for Sparking on b208; FC keeps what it had */
    assert(!unsetenv("DM_VK_MALI_BC_DECODE")&&!unsetenv("DM_VK_MALI_STAGING")&&!unsetenv("DM_DIRTY_CHUNK")&&!unsetenv("MC7_TRUNC_OPT"));
    reset("/t/010035F022078000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!getenv("DM_VK_MALI_BC_DECODE")&&!getenv("DM_VK_MALI_STAGING")&&!getenv("DM_DIRTY_CHUNK"));
    reset("/t/0100C49025D3E000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_MALI_BC_DECODE"),"1")&&!strcmp(getenv("DM_VK_MALI_STAGING"),"1")&&!getenv("MC7_TRUNC_OPT"));
    /* 242 (P185/P188): 26 ms 2-stage ADPF span target without max GPU floor, PN_LOCK_SPIN=50, and FC 0.2.2+ preserves background PSO_ASYNC=2 */
    assert(!unsetenv("DM_VK_GPU_FLOOR")&&!unsetenv("DM_VK_GPU_FLOOR_ADPF")&&!unsetenv("DM_VK_ADPF_SPAN")&&!unsetenv("DM_VK_GPU_FLOOR_PERIOD")&&!unsetenv("DM_VK_ENC_SPIN")&&!unsetenv("PN_LOCK_SPIN")&&!unsetenv("MC7_POWER_PROFILE")&&!unsetenv("MC7_GPU_FLOOR")&&!unsetenv("MC7_ADPF_SPAN")&&!unsetenv("MC7_FLOOR_PERIOD"));
    reset("/t/010035F022078000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"),"100")&&!strcmp(getenv("DM_VK_GPU_FLOOR_PERIOD"),"26")&&!strcmp(getenv("DM_VK_GPU_FLOOR"),"0")&&!strcmp(getenv("DM_VK_GPU_FLOOR_ADPF"),"0"));
    assert(!strcmp(getenv("DM_VK_ADPF"),"1")&&!strcmp(getenv("DM_VK_ADPF_GPU"),"1")&&!strcmp(getenv("DM_VK_ADPF_PIPELINE"),"1"));
    assert(!strcmp(getenv("DM_VK_ENC_SPIN"),"8")&&!strcmp(getenv("PN_LOCK_SPIN"),"50"));
    assert(!unsetenv("DM_VK_GPU_FLOOR")&&!unsetenv("DM_VK_GPU_FLOOR_ADPF")&&!unsetenv("DM_VK_ADPF_SPAN")&&!unsetenv("DM_VK_GPU_FLOOR_PERIOD")&&!setenv("MC7_POWER_PROFILE","performance",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_ADPF_SPAN"),"100")&&!strcmp(getenv("DM_VK_GPU_FLOOR_PERIOD"),"0")&&!strcmp(getenv("DM_VK_GPU_FLOOR"),"1")&&!strcmp(getenv("DM_VK_GPU_FLOOR_ADPF"),"1"));
    assert(!unsetenv("MC7_POWER_PROFILE"));
    reset("/t/0100C49025D3E000");
    assert(!setenv("DM_BUILD_COMMIT","cd676cc6d68d",1)&&!setenv("DM_VK_PSO_ASYNC","2",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"2"));
    assert(!setenv("DM_BUILD_COMMIT","663e598b3c93",1)&&!setenv("DM_VK_PSO_ASYNC","2",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"0"));
    puts("118.40.242 Sparking! ZERO / FC 27 / Hogwarts defaults & 26ms ADPF span PASS");
    return 0;
}
