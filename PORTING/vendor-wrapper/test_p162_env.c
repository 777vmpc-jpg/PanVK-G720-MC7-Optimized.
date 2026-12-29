/* SPDX-License-Identifier: GPL-3.0-or-later
 * The two switches of the host the driver sets for P160, P162 and P167, with the driver's own lines (p162_env.inc: the head of p59_gpu_prof, which every game on every host comes by):
 * 220 had the first in a block that the user's host never enters. argv[1]: fc, other, off, own */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include "mc7_p160_room.h"
static const char *title;static bool newer=true;
static bool nx_compat_mode(void){return true;}
static bool p1_title(const char *t){return !strcmp(t,title);}
static bool p1_host_0221(const char *b){return b&&newer;}
#define LOGI(...) (printf(__VA_ARGS__),puts(""))
#include "p162_env.inc"
#define IS(k,v) do{const char *e=getenv(k);if((v)==NULL?e!=NULL:!e||strcmp(e,(v)?(v):"")){printf("FAIL %s is %s\n",k,e?e:"unset");return 1;}}while(0)
int main(int c,char **v){
    if(c<2)return 2;
    const bool other=!strcmp(v[1],"other"),off=!strcmp(v[1],"off"),own=!strcmp(v[1],"own"),pw_off=!strcmp(v[1],"pw_off"),coop_on=!strcmp(v[1],"coop_on");
    title=other?"/010035F022078000":"/0100C49025D3E000";
    setenv("DM_COOP","auto",1);
    setenv("DM_COOP_DISCOVERY",coop_on?"1":"0",1);
    if(off)setenv("MC7_POOL_ROOM","0",1);
    if(pw_off)setenv("MC7_PRESENT_PREWAIT","1",1);
    if(own){
        setenv("DM_VK_DEFER_FREE","0",1);setenv("DM_VK_PRESENT_PREWAIT","1",1);setenv("MC7_TM_FOUR","1",1);
        setenv("MC7_COOP","1",1);setenv("DM_VK_PSO_ASYNC","0",1);setenv("DM_VK_PSO_SLOTS","1",1);
        setenv("DM_VK_CHUNK","512",1);setenv("DM_VK_REUP_SAME","0",1);setenv("DM_VK_UB_INC","0",1);setenv("DM_VK_IMG_GPU_ONCE","0",1);
    }
    p59_gpu_prof("a host");
    const char *none=NULL;
    IS("DM_VK_DEFER_FREE",off?none:own?"0":"1");
    IS("DM_VK_PRESENT_PREWAIT",pw_off?none:own?"1":"0");
    IS("DM_COOP",(coop_on||own)?"auto":"0");
    IS("MC7_TM_FOUR",other?none:own?"1":"0");
    IS("DM_VK_PSO_ASYNC",other?none:own?"0":"2");
    IS("DM_VK_PSO_SLOTS",other?none:own?"1":"2");
    IS("DM_VK_CHUNK",other?none:own?"512":"2048");
    IS("DM_VK_REUP_SAME",other?none:own?"0":"1");
    IS("DM_VK_UB_INC",other?none:own?"0":"1");
    IS("DM_VK_IMG_GPU_ONCE",other?none:own?"0":"1");
    printf("P162/P187-P190 %s PASS\n",v[1]);return 0;
}
