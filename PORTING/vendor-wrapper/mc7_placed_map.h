/* SPDX-License-Identifier: GPL-3.0-or-later
 * Helpers for exposing the bridge's tested, full-allocation placed-map path.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>

struct mc7_pnext_detach {
    VkBaseOutStructure **root;
    VkBaseOutStructure *prev;
    VkBaseOutStructure *node;
    VkBaseOutStructure *old_root;
    VkBaseOutStructure *old_next;
    bool detached;
};

/* Temporarily unlink one input/output structure while calling the native
 * implementation, which does not implement this bridge-owned extension.
 * The caller must restore it before returning to the application. */
static inline bool mc7_pnext_detach_sType(
    VkBaseOutStructure **root, VkStructureType sType,
    struct mc7_pnext_detach *state)
{
    if (!root || !state) return false;
    *state = (struct mc7_pnext_detach){0};
    VkBaseInStructure *prev = NULL;
    VkBaseInStructure *p = (VkBaseInStructure *)*root;
    while (p && p->sType != sType) {
        prev = p;
        p = (VkBaseInStructure *)p->pNext;
    }
    if (!p) return false;
    state->root = root;
    state->node = (VkBaseOutStructure *)p;
    state->prev = (VkBaseOutStructure *)prev;
    if (prev) {
        state->old_next = state->prev->pNext;
        state->prev->pNext = (VkBaseOutStructure *)p->pNext;
    } else {
        state->old_root = *root;
        *root = (VkBaseOutStructure *)p->pNext;
    }
    state->detached = true;
    return true;
}

static inline void mc7_pnext_restore(struct mc7_pnext_detach *state)
{
    if (!state || !state->detached) return;
    if (state->prev) state->prev->pNext = state->old_next;
    else if (state->root) *state->root = state->old_root;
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
