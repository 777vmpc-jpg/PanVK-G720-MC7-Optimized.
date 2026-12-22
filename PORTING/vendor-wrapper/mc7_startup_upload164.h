/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
/* b208 vka_up_point uses a fixed 64 MiB first-content batch. A 32 MiB
 * in-flight cap can force that one batch to retire before recording more.
 * Only use enough room for one batch, for a short startup with headroom.
 * Never force a user override, never modify the host's actual batch size. */
static inline bool mc7_startup_upload_try(bool exact_fc,unsigned available,
                                          const char *prior,const char *baseline,bool can_refresh){
    return exact_fc&&can_refresh&&!prior&&baseline&&!strcmp(baseline,"32")&&available>=2560u;
}
static inline bool mc7_startup_upload_stop(uint64_t elapsed_us,unsigned available,uint64_t crowd_refresh){
    return elapsed_us>=70000000ull||!available||available<1536u||crowd_refresh!=0;
}
