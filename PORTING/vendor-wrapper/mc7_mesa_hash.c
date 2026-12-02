/* SPDX-License-Identifier: GPL-3.0-or-later
 * Build the Mesa-pinned xxHash in a separate non-LTO translation unit.
 * The caller always verifies the full input after a hash hit.
 * Third-party notices: MESA-HYBRID.md. */
#include <stddef.h>
#include <stdint.h>
#define XXH_INLINE_ALL
#define XXH_FORCE_MEMORY_ACCESS 0
#include "xxhash.h"
uint64_t mc7_mesa_hash(const uint32_t *src,size_t n){
    return XXH64(src,n*sizeof(*src),0);
}
