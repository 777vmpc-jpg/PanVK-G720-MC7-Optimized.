/* SPDX-License-Identifier: MIT */
#ifndef MC7_B16_PEANUTS_POLICY_H
#define MC7_B16_PEANUTS_POLICY_H
#include <stdbool.h>
#include <stdint.h>
bool mc7_b163_db_queue(uint64_t gpu, uint64_t cores);

/* Only the pre-created spare changes. Keep initial creation, synchronous
 * fallback and the firmware's growth limit intact. */
static inline uint32_t mc7_db_spare_chunks(bool db, uint32_t initial)
{
   return db && initial == 10 ? 6 : initial;
}

/* Retry an unfinished spare at the next draw submission. Stop deferring
 * at twice either budget, well before the original 4x pressure path.
 * Divide to avoid overflow if counters saturate. */
static inline bool mc7_db_can_defer(uint64_t jobs, uint64_t work,
                                    uint32_t interval, uint64_t budget)
{
   return interval && budget && jobs / 2 < interval && work / 2 < budget;
}
bool mc7_b162_fc_visibility(uint64_t gpu, uint64_t cores);
/* Returns true only for an exact reviewed title/revision. A readiness probe
 * can return false and the later Vulkan hooks will retry. */
bool mc7_b16_policy_apply(void);
bool mc7_b161_fc_guard(void);
void mc7_b16_policy_late(void);
#endif
