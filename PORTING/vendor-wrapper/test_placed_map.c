/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_placed_map.h"

int main(void)
{
    VkPhysicalDeviceMapMemoryPlacedFeaturesEXT placed = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT
    };
    VkPhysicalDeviceVulkan13Features f13 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .pNext = &placed
    };
    VkBaseOutStructure *chain = (VkBaseOutStructure *)&f13;
    struct mc7_pnext_detach d;
    assert(mc7_pnext_detach_sType(&chain,
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT, &d));
    assert(f13.pNext == NULL);
    assert(d.node == (VkBaseOutStructure *)&placed);
    mc7_pnext_restore(&d);
    assert(f13.pNext == &placed);

    chain = (VkBaseOutStructure *)&placed;
    assert(mc7_pnext_detach_sType(&chain,
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT, &d));
    assert(chain == NULL);
    mc7_pnext_restore(&d);
    assert(chain == (VkBaseOutStructure *)&placed);

    mc7_placed_features_set(&placed, true, true);
    assert(placed.memoryMapPlaced == VK_TRUE);
    assert(placed.memoryMapRangePlaced == VK_FALSE);
    assert(placed.memoryUnmapReserve == VK_TRUE);
    mc7_placed_features_set(&placed, false, true);
    assert(placed.memoryMapPlaced == VK_FALSE);
    assert(placed.memoryMapRangePlaced == VK_FALSE);
    assert(placed.memoryUnmapReserve == VK_FALSE);
    assert(mc7_placed_min_alignment(4096) == 4096);
    assert(mc7_placed_min_alignment(16384) == 16384);
    assert(mc7_placed_min_alignment(0) == 4096);
    puts("R76 placed-map feature-chain tests passed");
    return 0;
}
