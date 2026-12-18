/* SPDX-License-Identifier: GPL-3.0-or-later
 * P65 historical (118.40.118): FC 27 started in handheld mode.
 * P86 reverses that default per user request; the history below explains
 * why the original handheld fallback existed.
 *
 * Every 0.1.11 log, and 2.0 with the pack 0.1.11 made, has the launcher line
 * "env DM_OPMODE=0": the game drew 1280x720. The pack Peanuts Native 2.0
 * made for update 655360 (main build 731ae9fe...) left that line out, so the
 * host took the profile's console mode: docked, 1920x1080 targets. 116/117
 * on 2.0: GPU 21.6-25.9 ms p50 a frame (17.4 ms on 0.1.11 handheld), images
 * up to 1.6 GiB, and the game killed by the low-memory killer at a PSS of
 * 4.8 GB. Handheld is the game's own 720p mode, not a render scale.
 *
 * Set at the readiness open of the HAL, before the host starts: the host
 * reads DM_OPMODE once, at the game's first query (hle_oe.c dm_opmode).
 * Only the FC 27 builds seen in the logs (PN_BUILD_ID, readiness
 * environment); P86 now keeps a mode the launcher sets and otherwise
 * selects docked (1), never forces handheld.
 */
#pragma once
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdbool.h>
static inline bool mc7_fc27_build(void){
    static const char *const builds[]={"464512b32a94dd3b6517a5b5d711d0d0",   /* update 524288 */
                                       "731ae9feaa0c8856657f5123951cf2d2"};  /* update 655360 */
    const char *b=getenv("PN_BUILD_ID");
    if(!b||strlen(b)<32)return false;
    for(unsigned i=0;i<sizeof(builds)/sizeof(builds[0]);i++)
        if(!strncasecmp(b,builds[i],32))return true;
    return false;
}
/* P86: no driver-forced handheld. Preserve the app's explicit selection,
 * default to the 1080p console mode on either reviewed FC build. */
static inline int mc7_fc_console_prepare(void){
    if(!mc7_fc27_build())return 0;
    const char *m=getenv("DM_OPMODE");
    if(m&&*m)return 2;
    return setenv("DM_OPMODE","1",0)?-3:4;
}
