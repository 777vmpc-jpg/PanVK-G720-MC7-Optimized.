/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Retention only: never cap a live allocation or discard submitted work.
 * Zero available means unknown; maintain the previous policy. */
static inline uint64_t mc7_scratch_keep_limit(uint64_t live, unsigned available_mib, bool retain) {
    if (!retain || live >= (64ull<<20)) return 0;
    if (available_mib && available_mib < 768) return 0;
    if (available_mib && available_mib < 1536) return 512ull<<10;
    return live < (32ull<<20) ? (2ull<<20) : (1ull<<20);
}
