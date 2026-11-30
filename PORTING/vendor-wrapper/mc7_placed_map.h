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

/* NXNative readiness creates a temporary device with BDA -> placed,
 * unlike its full Vulkan 1.1/1.2/1.3 launch chain. Never mutate the
 * application's input structures or forward the synthetic feature. */
struct mc7_probe_feature_chain {
    VkPhysicalDeviceBufferDeviceAddressFeatures bda;
    VkPhysicalDeviceMapMemoryPlacedFeaturesEXT placed;
};
static inline bool mc7_copy_probe_features(const VkBaseInStructure *src,
                                           struct mc7_probe_feature_chain *dst)
{
    if (!src || !dst ||
        src->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES)
        return false;
    const VkPhysicalDeviceBufferDeviceAddressFeatures *bda =
        (const VkPhysicalDeviceBufferDeviceAddressFeatures *)src;
    const VkBaseInStructure *tail = (const VkBaseInStructure *)bda->pNext;
    if (!tail || tail->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT)
        return false;
    const VkPhysicalDeviceMapMemoryPlacedFeaturesEXT *placed =
        (const VkPhysicalDeviceMapMemoryPlacedFeaturesEXT *)tail;
    if (placed->pNext || placed->memoryMapRangePlaced ||
        (placed->memoryUnmapReserve && !placed->memoryMapPlaced))
        return false;
    dst->bda = *bda;
    dst->placed = *placed;
    dst->bda.pNext = NULL;
    dst->placed.pNext = NULL;
    return true;
}
