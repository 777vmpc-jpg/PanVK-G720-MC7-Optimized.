/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_placed_map.h"

int main(void)
{
    VkPhysicalDeviceMapMemoryPlacedFeaturesEXT placed = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT
    };
    VkPhysicalDeviceVulkan12Features f12 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
        .pNext = &placed
    };
    VkPhysicalDeviceVulkan13Features f13 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .pNext = &f12
    };
    VkBaseOutStructure *chain = (VkBaseOutStructure *)&f13;
    struct mc7_pnext_detach d;

    /* Detach an interior node after two native feature structures. */
    assert(mc7_pnext_detach_sType(&chain,
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT, &d));
    assert(f13.pNext == &f12);
    assert(f12.pNext == NULL);
    assert(d.node == (VkBaseOutStructure *)&placed);
    mc7_pnext_restore(&d);
    assert(f12.pNext == &placed);

    /* Detach the head, then restore the exact original root. */
    chain = (VkBaseOutStructure *)&placed;
    assert(mc7_pnext_detach_sType(&chain,
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT, &d));
    assert(chain == NULL);
    mc7_pnext_restore(&d);
    assert(chain == (VkBaseOutStructure *)&placed);

    /* Missing nodes must not mutate the input chain. */
    f12.pNext = NULL;
    chain = (VkBaseOutStructure *)&f13;
    assert(!mc7_pnext_detach_sType(&chain,
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_FEATURES_EXT, &d));
    assert(chain == (VkBaseOutStructure *)&f13);
    assert(f13.pNext == &f12 && f12.pNext == NULL);
    f12.pNext = &placed;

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
    /* The real readiness chain: preserve BDA, strip only placed features. */
    VkPhysicalDeviceBufferDeviceAddressFeatures bda = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES,
        .pNext = &placed, .bufferDeviceAddress = VK_TRUE
    };
    struct mc7_probe_feature_chain probe = {0};
    mc7_placed_features_set(&placed, true, true);
    assert(mc7_copy_probe_features((const VkBaseInStructure *)&bda, &probe));
    assert(probe.bda.sType == bda.sType && probe.bda.bufferDeviceAddress == VK_TRUE);
    assert(probe.bda.pNext == NULL && probe.placed.pNext == NULL);
    assert(probe.placed.memoryMapPlaced && probe.placed.memoryUnmapReserve);
    assert(bda.pNext == &placed);
    placed.memoryMapRangePlaced = VK_TRUE;
    assert(!mc7_copy_probe_features((const VkBaseInStructure *)&bda, &probe));
    placed.memoryMapRangePlaced = VK_FALSE;
    placed.memoryMapPlaced = VK_FALSE;
    assert(!mc7_copy_probe_features((const VkBaseInStructure *)&bda, &probe));
    mc7_placed_features_set(&placed, true, false);
    assert(mc7_copy_probe_features((const VkBaseInStructure *)&bda, &probe));
    assert(!probe.placed.memoryUnmapReserve);
    placed.pNext = &f13;
    assert(!mc7_copy_probe_features((const VkBaseInStructure *)&bda, &probe));
    placed.pNext = NULL;
    bda.pNext = NULL;
    assert(!mc7_copy_probe_features((const VkBaseInStructure *)&bda, &probe));
    puts("R77 placed-map feature-chain and readiness BDA tests passed");
    return 0;
}
