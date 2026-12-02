/* SPDX-License-Identifier: GPL-3.0-or-later
 * MC7 original conservative memory-budget estimator.
 * Not a VK_EXT_memory_budget implementation: explicit application allocations
 * are a lower-bound estimate, not all allocations in the proprietary HAL. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#define MC7_MIB UINT64_C(1048576)
static inline bool mc7_heap_add(uint64_t *used,uint64_t bytes){
    if(bytes>UINT64_MAX-*used)return false;
    *used+=bytes;return true;
}
static inline bool mc7_heap_remove(uint64_t *used,uint64_t bytes){
    if(bytes>*used)return false;
    *used-=bytes;return true;
}
static inline uint64_t mc7_shared_heap_budget(uint64_t size,uint64_t used,
                                             uint64_t available,uint64_t reserve){
    if(used>=size)return size;
    uint64_t headroom=available>reserve?available-reserve:0;
    if(headroom>size-used)headroom=size-used;
    return used+headroom;
}
