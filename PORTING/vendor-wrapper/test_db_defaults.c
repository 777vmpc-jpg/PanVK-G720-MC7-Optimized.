/* SPDX-License-Identifier: GPL-3.0-or-later */
/* 118.40.137: the host switches the bridge sets for Sparking! ZERO, FC 27 and Hogwarts Legacy (mc7_peanut_gpt.h). */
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
    /* Sparking! ZERO: the host's own default for texel-buffer write-back (its README: no skipped draws, no missing slashes and auras); SB_GW off beside it */
    reset("/t/010035F022078000");
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"1"));
    assert(!strcmp(getenv("DM_VK_SB_GW"),"0"));
    /* the user's value wins both ways */
    reset("/t/010035F022078000");
    assert(!setenv("MC7_TBUF_GW","0",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"0"));
    assert(!getenv("DM_VK_SB_GW"));
    reset("/t/010035F022078000");
    assert(!setenv("DM_VK_SB_GW","1",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_SB_GW"),"1"));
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
    puts("118.40.137 Sparking! ZERO / FC 27 / Hogwarts texel-buffer write-back defaults PASS");
    return 0;
}
