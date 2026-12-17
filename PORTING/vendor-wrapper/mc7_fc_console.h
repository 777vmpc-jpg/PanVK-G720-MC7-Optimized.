/* SPDX-License-Identifier: GPL-3.0-or-later
 * P65 (118.40.118): EA SPORTS FC 27 starts in handheld mode, as Peanuts
 * Native 0.1.11 started it.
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
 * environment); a mode the launcher sets is kept; MC7_FC_DOCKED=1 leaves
 * the host's docked default.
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
/* 0 not FC 27, 1 handheld set, 2 launcher's mode kept, 3 docked asked,
 * 4 native docked default kept on update 655360, -3 environment failure.
 * 118.40.128: the device's 114 capture on this update used 1080p and the
 * 16384x34 pool image was learned on upload 10 (1.192 s); 127 forced 720p
 * and learned it on upload 41 (2.684 s). Stop forcing handheld for this
 * exact build so we can compare 1080p with the same native 20:9 plan.
 * Explicit launcher/driver selections still win. */
static inline int mc7_fc_console_prepare(void){
    if(!mc7_fc27_build())return 0;
    const char *d=getenv("MC7_FC_DOCKED");
    if(d&&*d&&strcmp(d,"0"))return 3;
    const char *m=getenv("DM_OPMODE");
    if(m&&*m)return 2;
    if((!d||!*d)&&!strncasecmp(getenv("PN_BUILD_ID"),"731ae9feaa0c8856657f5123951cf2d2",32))return 4;
    return setenv("DM_OPMODE","0",0)?-3:1;
}
