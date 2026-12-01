/* SPDX-License-Identifier: GPL-3.0-or-later
 * R124: positive-only command-buffer memo; no cached miss or freed pointer.
 * Use the registry's full bucket index so unrelated registry buckets never
 * evict each other. Existing per-bucket destruction epoch governs lifetime.
 */
#pragma once
#include <stdint.h>
#define MC7_CMD_BUCKETS 1024u
struct mc7_cmd_memo { VkCommandBuffer cb; struct bc_cmd *ptr; uint64_t epoch; };
static inline struct bc_cmd *mc7_cmd_memo_get(const struct mc7_cmd_memo *e,VkCommandBuffer cb,uint64_t epoch)
{
    return e->cb==cb && e->epoch==epoch ? e->ptr : NULL;
}
static inline void mc7_cmd_memo_put(struct mc7_cmd_memo *e,VkCommandBuffer cb,struct bc_cmd *ptr,uint64_t epoch)
{
    if(ptr)*e=(struct mc7_cmd_memo){cb,ptr,epoch};
}
