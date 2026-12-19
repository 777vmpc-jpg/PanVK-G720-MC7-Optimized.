/* SPDX-License-Identifier: MIT */
#ifndef MALI_PEANUTS_POLICY_H
#define MALI_PEANUTS_POLICY_H
#include <stdbool.h>

/* MC7: environment defaults for the titles captured on Peanuts Native
 * (FC and Sparking ZERO on host b208b0cc8ca4). Never overrides a value
 * the launcher or the user set. Returns true when a profile applied. */
bool mali_peanuts_policy_apply(void);
/* Retried from vkCreateInstance: the launcher may set DM_TEMP after the
 * library is loaded. Idempotent. */
void mali_peanuts_policy_late(void);
#endif
