/* SPDX-License-Identifier: MIT */
#ifndef MC7_B16_PEANUTS_POLICY_H
#define MC7_B16_PEANUTS_POLICY_H
#include <stdbool.h>
#include <stdint.h>
bool mc7_b163_db_queue(uint64_t gpu, uint64_t cores);

/* The capacity is fixed before the first HEAP_SET. One slot is active. */
#define MC7_DB_MAX_SLOTS 8u
static inline uint32_t mc7_queue_slots(bool db)
{
   return db ? MC7_DB_MAX_SLOTS : 4u;
}

static inline uint32_t mc7_next_slot(uint32_t slot, uint32_t slots)
{
   return (slot + 1u) % slots;
}

/* Batch small draws up to twice the default estimate. The existing
 * 4x pressure test uses the original budget. Leave overrides intact. */
static inline uint64_t mc7_renew_threshold(bool db, uint64_t work)
{
   return db && work == 65536u ? 131072u : work;
}
bool mc7_b162_fc_visibility(uint64_t gpu, uint64_t cores);
/* Returns true only for an exact reviewed title/revision. A readiness probe
 * can return false and the later Vulkan hooks will retry. */
bool mc7_b16_policy_apply(void);
bool mc7_b161_fc_guard(void);
void mc7_b16_policy_late(void);
#endif
