/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include "mc7_peanut_gpt.h"

int main(void){
    const char *build="24f42e1b109d";
    assert(p1_is_020(build));
    assert(p1_is_020("24f42e1b109dde7fd6c86c4fa5b66fec12379739"));
    assert(!p1_is_020(NULL)&&!p1_is_020("")&&!p1_is_020("24f42e1b109d-local"));
    assert(!p1_is_020("24f42e1b109dde7fd6c86c4fa5b66fec12379730"));
    assert(!p1_is_020("663e598b3c93"));
    const char *titles[]={"010035F022078000","0100C49025D3E000","0100F7E00C70E000"};
    const char *keys[]={"DM_VK_GPU_FLOOR","DM_VK_GPU_FLOOR_ADPF","DM_VK_GPU_FLOOR_VIA",
        "DM_VK_ADPF_SPAN","DM_VK_CLASSIC_RP","DM_VK_TBUF_GW","DM_VK_PSO_ASYNC",
        "DM_VK_UPLOAD_MT","DM_VK_UPLOAD_MT_MIN","DM_MEM_FILEBACK","DM_MEM_FILEBACK_KINDS",
        "DM_RES_SCALE","DM_VK_MALI_STAGING","DM_VK_MALI_BC_DECODE"};
    assert(!setenv("DM_BUILD_COMMIT",build,1));
    unsetenv("MC7_CLASSIC_RP");unsetenv("MC7_TBUF_GW");
    unsetenv("MC7_UPLOAD_MT");unsetenv("MC7_UPLOAD_MT_MIN");
    for(unsigned t=0;t<sizeof(titles)/sizeof(*titles);t++){
        char path[80];snprintf(path,sizeof(path),"/data/game/%s",titles[t]);
        assert(!setenv("DM_TEMP",path,1));
        assert(!p1_reviewed_host(build)&&!p1_is_0111(build));
        assert(!p40_push_requested(build,"1")&&!p63_etc_title_host(build));
        for(unsigned k=0;k<sizeof(keys)/sizeof(*keys);k++)unsetenv(keys[k]);
        mc7_peanut_gpt_apply_defaults(false);
        for(unsigned k=0;k<sizeof(keys)/sizeof(*keys);k++)assert(!getenv(keys[k]));
        /* Explicit zero and nonzero settings must survive repeated init. */
        for(unsigned k=0;k<sizeof(keys)/sizeof(*keys);k++)assert(!setenv(keys[k],k%2?"0":"7",1));
        mc7_peanut_gpt_apply_defaults(false);
        mc7_peanut_gpt_apply_defaults(false);
        for(unsigned k=0;k<sizeof(keys)/sizeof(*keys);k++)assert(!strcmp(getenv(keys[k]),k%2?"0":"7"));
    }
    assert(!setenv("MC7_CLASSIC_RP","0",1));
    assert(!setenv("MC7_TBUF_GW","1",1));
    assert(!setenv("MC7_UPLOAD_MT","2",1));
    assert(!setenv("MC7_UPLOAD_MT_MIN","131072",1));
    mc7_peanut_gpt_apply_defaults(false);
    assert(!strcmp(getenv("DM_VK_CLASSIC_RP"),"0"));
    assert(!strcmp(getenv("DM_VK_TBUF_GW"),"1"));
    assert(!strcmp(getenv("DM_VK_UPLOAD_MT"),"2"));
    assert(!strcmp(getenv("DM_VK_UPLOAD_MT_MIN"),"131072"));
    p1_mc7_host=true;assert(!p1_is_020(build));p1_mc7_host=false;
    assert(!mc7_peanuts_020_defaults("unknown"));
    puts("Peanuts 0.2.0 policy: native defaults, explicit overrides and legacy gates PASS");
    return 0;
}
