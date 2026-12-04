#pragma once
/* P38: pure bounded policy, tested independently of Vulkan.
 * FC-only, source-reviewed 0.1.11. Future revisions receive only host
 * defaults with no native dispatch / command / memory emulation expansion. */
struct mc7_p38_budget {
    const char *reserve, *batch, *inflight, *prewarm;
};
static inline struct mc7_p38_budget mc7_p38_budget_for(unsigned avail){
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
    if(avail<512u)return 2;
    if(avail<768u)return old==2u&&avail<640u?2u:1u;
    if(avail<1024u)return 1;
    if(avail<1280u)return old==2u?1u:old;
    return 0;
}
