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
        /* NC21: NC20 FC collapsed below 512 MiB despite a 512 MiB
         * cache floor; GPU-written images cannot be discarded. Reduce
         * temporary upload concurrency and cold compilation before entry.
         * Do not lower the cache floor or discard live images. */
        if(!avail||avail<2048u)
            return (struct mc7_p38_budget){"1536","8","16","256"};
        if(avail<3072u)
            return (struct mc7_p38_budget){"1536","8","24","1024"};
        if(avail<3584u)
            return (struct mc7_p38_budget){"1408","16","32","1024"};
        return (struct mc7_p38_budget){"1280","24","48","2048"};
    }
    if(!avail || avail<1536u)
        return (struct mc7_p38_budget){"1024","16","32","1024"};
    /* The FC ETC2 run started with 3110 MiB but dipped to 528 MiB
     * around the match. Keep that startup in the smaller upload tier. */
    if(avail<3584u)
        return (struct mc7_p38_budget){"1024","16","48","2048"};
    return (struct mc7_p38_budget){"896","24","64","3072"};
}
static inline unsigned mc7_p38_pressure(unsigned avail,unsigned old){
    if(!avail)return old;
    /* Release completed scratch before system reclaim becomes severe.
     * Hysteresis avoids allocating and immediately releasing each frame. */
    if(avail<896u)return 2;
    if(avail<1280u)return old==2u&&avail<1152u?2u:1u;
    if(avail<1536u)return 1;
    if(avail<1792u)return old==2u?1u:old;
    return 0;
}
