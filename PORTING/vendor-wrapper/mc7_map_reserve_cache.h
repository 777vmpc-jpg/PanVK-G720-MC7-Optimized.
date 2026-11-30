/* SPDX-License-Identifier: GPL-3.0-or-later
 * Cache only a PROT_NONE reservation installed by this bridge itself.
 * It is consumed before the next fixed alias attempt and is keyed by the
 * exact address and length. This is not a process-wide VMA snapshot.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct mc7_map_reservation {
    uintptr_t address;
    size_t size;
    bool valid;
};
static inline bool mc7_map_reservation_matches(
    const struct mc7_map_reservation *r, uintptr_t address, size_t size)
{
    return r && r->valid && address && size &&
           r->address == address && r->size == size;
}
static inline void mc7_map_reservation_set(
    struct mc7_map_reservation *r, uintptr_t address, size_t size)
{
    if (!r) return;
    r->address = address;
    r->size = size;
    r->valid = address != 0 && size != 0;
}
static inline void mc7_map_reservation_clear(struct mc7_map_reservation *r)
{
    if (!r) return;
    r->address = 0;
    r->size = 0;
    r->valid = false;
}
