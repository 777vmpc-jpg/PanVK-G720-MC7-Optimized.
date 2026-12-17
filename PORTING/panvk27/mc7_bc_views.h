/* SPDX-License-Identifier: MIT
 * Per-transcode image-view cache. Meta objects remain owned by the recording
 * command buffer. Evicting an entry never destroys an in-flight GPU object.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MC7_BC_VIEW_CACHE_SIZE 8

struct mc7_bc_view_key {
   uint32_t mip, base, layers;
};

struct mc7_bc_view_pair {
   struct mc7_bc_view_key key;
   VkImageView load, store;
};

struct mc7_bc_view_cache {
   struct mc7_bc_view_pair pair[MC7_BC_VIEW_CACHE_SIZE];
   uint32_t next;
};

static inline bool
mc7_bc_view_key_equal(struct mc7_bc_view_key a, struct mc7_bc_view_key b)
{
   return a.mip == b.mip && a.base == b.base && a.layers == b.layers;
}

static inline bool
mc7_bc_view_lookup(const struct mc7_bc_view_cache *cache,
                   struct mc7_bc_view_key key, VkImageView *load, VkImageView *store)
{
   for (uint32_t i = 0; i < MC7_BC_VIEW_CACHE_SIZE; ++i) {
      const struct mc7_bc_view_pair *entry = &cache->pair[i];
      if (entry->load != VK_NULL_HANDLE &&
          mc7_bc_view_key_equal(entry->key, key)) {
         *load = entry->load;
         *store = entry->store;
         return true;
      }
   }
   return false;
}

static inline void
mc7_bc_view_insert(struct mc7_bc_view_cache *cache,
                   struct mc7_bc_view_key key, VkImageView load, VkImageView store)
{
   cache->pair[cache->next] = (struct mc7_bc_view_pair){key, load, store};
   cache->next = (cache->next + 1) % MC7_BC_VIEW_CACHE_SIZE;
}
