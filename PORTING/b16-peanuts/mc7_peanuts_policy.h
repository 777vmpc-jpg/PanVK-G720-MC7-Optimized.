/* SPDX-License-Identifier: MIT */
#ifndef MC7_B16_PEANUTS_POLICY_H
#define MC7_B16_PEANUTS_POLICY_H
#include <stdbool.h>
/* Returns true only for an exact reviewed title/revision. A readiness probe
 * can return false and the later Vulkan hooks will retry. */
bool mc7_b16_policy_apply(void);
bool mc7_b161_fc_guard(void);
void mc7_b16_policy_late(void);
#endif
