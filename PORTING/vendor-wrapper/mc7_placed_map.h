/* SPDX-License-Identifier: GPL-3.0-or-later
 * Helpers for exposing the bridge's tested, full-allocation placed-map path.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>

struct mc7_pnext_detach {
    VkBaseOutStructure **link;
    VkBaseOutStructure *node;
    VkBaseOutStructure *old_next;
    bool detached;
};

/* Temporarily unlink one input/output structure while calling the native
 * implementation, which does not implement this bridge-owned extension.
 * Keep the exact pointer-to-link so head and interior nodes are handled
 * identically, without casting the const input-chain representation. */
static inline bool mc7_pnext_detach_sType(
    VkBaseOutStructure **root, VkStructureType sType,
    struct mc7_pnext_detach *state)
{
    if (!root || !state) return false;
    *state = (struct mc7_pnext_detach){0};
    VkBaseOutStructure **link = root;
    while (*link && (*link)->sType != sType)
        link = &(*link)->pNext;
    if (!*link) return false;
    state->link = link;
    state->node = *link;
    state->old_next = state->node->pNext;
    *link = state->old_next;
    state->detached = true;
    return true;
}

static inline void mc7_pnext_restore(struct mc7_pnext_detach *state)
{
    if (!state || !state->detached || !state->link || !state->node) return;
    state->node->pNext = state->old_next;
    *state->link = state->node;
    state->detached = false;
}

static inline void mc7_placed_features_set(
    VkPhysicalDeviceMapMemoryPlacedFeaturesEXT *f,
    bool memoryMapPlaced, bool memoryUnmapReserve)
{
    if (!f) return;
    f->memoryMapPlaced = memoryMapPlaced ? VK_TRUE : VK_FALSE;
    f->memoryMapRangePlaced = VK_FALSE;
    f->memoryUnmapReserve = memoryMapPlaced && memoryUnmapReserve ? VK_TRUE : VK_FALSE;
}

static inline VkDeviceSize mc7_placed_min_alignment(long pageSize)
{
    return pageSize > 0 ? (VkDeviceSize)pageSize : (VkDeviceSize)4096;
}
