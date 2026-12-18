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
    puts("118.40.141 Sparking! ZERO / FC 27 / Hogwarts texel-buffer write-back defaults PASS");
    /* 118.40.142: Sparking! ZERO's pipelines on the frame path over the launcher's background default; MC7_DB_PSO_ASYNC keeps another choice */
    reset("/t/010035F022078000");
    assert(!unsetenv("MC7_DB_PSO_ASYNC")&&!setenv("DM_VK_PSO_ASYNC","2",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"0"));
    reset("/t/010035F022078000");
    assert(!setenv("MC7_DB_PSO_ASYNC","2",1)&&!setenv("DM_VK_PSO_ASYNC","2",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"2"));
    assert(!unsetenv("MC7_DB_PSO_ASYNC"));
    /* other titles keep the launcher's choice (FC 27 is synchronous already) */
    reset("/t/0100F7E00C70E000");
    assert(!setenv("DM_VK_PSO_ASYNC","2",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"2"));
    reset("/t/0100C49025D3E000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"0"));
    puts("118.40.142 Sparking! ZERO synchronous pipelines (host README) PASS");
    return 0;
}
