/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdatomic.h>
#include <stdbool.h>
/* An optional registry can avoid locking/scanning when there are no
 * registered live objects. Update counts only under the registry mutex,
 * after inserting or erasing a real slot. Vulkan object lifetime provides
 * the synchronization for caller-visible handles. Counters never identify
 * a particular object; all nonempty registry lookups still take the lock. */
static inline bool mc7_optional_any(const atomic_uint *live){
    return atomic_load_explicit(live,memory_order_acquire)!=0;
}
static inline void mc7_optional_add(atomic_uint *live){
    atomic_fetch_add_explicit(live,1,memory_order_release);
}
static inline void mc7_optional_remove(atomic_uint *live){
    atomic_fetch_sub_explicit(live,1,memory_order_release);
}
