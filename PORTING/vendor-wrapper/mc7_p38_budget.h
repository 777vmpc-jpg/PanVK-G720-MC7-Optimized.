#pragma once
#include <stdbool.h>
/* P38: pure bounded policy, tested independently of Vulkan.
 * FC-only, source-reviewed 0.1.11. Future revisions receive only host
 * defaults with no native dispatch / command / memory emulation expansion. */
struct mc7_p38_budget {
    const char *reserve, *batch, *inflight, *prewarm;
};
static inline struct mc7_p38_budget mc7_p38_budget_for(unsigned avail,bool android17){
    /* The Android 17 FC trace with the BC decoder fell from 3082 MiB to
     * 376 MiB during the match. Limit cache growth and upload occupancy
     * before the working set expands. The host still sizes the cache live. */
    if(android17){
        if(avail<3584u)
            return (struct mc7_p38_budget){"1280","16","32","4096"};
        return (struct mc7_p38_budget){"1152","24","48","4096"};
    }
    if(!avail || avail<1536u)
        return (struct mc7_p38_budget){"1024","16","32","4096"};
    /* The FC ETC2 run started with 3110 MiB but dipped to 528 MiB
     * around the match. Keep that startup in the smaller upload tier. */
    if(avail<3584u)
        return (struct mc7_p38_budget){"1024","16","48","4096"};
    return (struct mc7_p38_budget){"896","24","64","4096"};
}
/* B2: the exact Android 17 FC host fell from 3082 to 770 MiB free,
 * with major faults accumulating. Preserve existing upload batch sizes,
 * add a 256 MiB host reserve.
 * 235: the limits on the list of pipelines made ahead (1024 to 3072) are gone. A few weeks of play fill it with 1293 keys; the first 1024 were taken and
 * the newest, the menus' and those of the last matches, never: 64 pipelines were made inside a picture in the 234 run, 4.5 s in all. When memory runs short the host stops by itself (DM_VK_PREWARM_MEM_MB). */
static inline struct mc7_p38_budget mc7_b2_fc_budget(unsigned avail,bool android17,bool exact021){
    struct mc7_p38_budget b=mc7_p38_budget_for(avail,android17);
    if(exact021&&android17&&avail<3584u){b.reserve="1536";}
    return b;
}
static inline unsigned mc7_p38_pressure(unsigned avail,unsigned old){
    if(!avail)return old;
    if(avail<512u)return 2;
    if(avail<768u)return old==2u&&avail<640u?2u:1u;
    if(avail<1024u)return 1;
    if(avail<1280u)return old==2u?1u:old;
    return 0;
}
