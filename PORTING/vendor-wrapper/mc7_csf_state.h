/* SPDX-License-Identifier: GPL-3.0-or-later
 * Inspired by PanVK CSF compute_state_dirty(CS, DESC_STATE).
 * This is a Vulkan API shadow-state check, not a CSF packet encoder.
 * A non-null exact compute pipeline is only reusable while the caller
 * knows the state is valid. Alternative state APIs disable elision.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
static inline bool mc7_csf_compute_repeat(uint64_t previous,uint64_t next,
    bool state_known,bool alternate_api){
    return state_known&&!alternate_api&&next!=0&&previous==next;
}
