/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* All writes to the source plane have already completed in command order.
 * Combine only exact adjacent strips in the same subresource. No holes,
 * padding, additional mip levels or previously untouched blocks. */
static inline bool
mc7_bc_join(struct bc_emu_region *a, const struct bc_emu_region *b)
{
   if (a->sub.aspectMask != b->sub.aspectMask ||
       a->sub.mipLevel != b->sub.mipLevel ||
       a->offset.z != b->offset.z || a->extent.depth != b->extent.depth ||
       a->offset.x < 0 || a->offset.y < 0 || b->offset.x < 0 || b->offset.y < 0 ||
       !a->extent.width || !a->extent.height || !b->extent.width || !b->extent.height)
      return false;

   /* Adjacent array slices sharing the same rectangle can run in one
    * dispatch. Do not merge VK_REMAINING_ARRAY_LAYERS or overflow a range. */
   if (a->offset.x == b->offset.x && a->offset.y == b->offset.y &&
       a->extent.width == b->extent.width && a->extent.height == b->extent.height &&
       a->sub.layerCount && b->sub.layerCount &&
       a->sub.layerCount != VK_REMAINING_ARRAY_LAYERS &&
       b->sub.layerCount != VK_REMAINING_ARRAY_LAYERS &&
       (uint64_t)a->sub.baseArrayLayer + a->sub.layerCount == b->sub.baseArrayLayer &&
       (uint64_t)b->sub.baseArrayLayer + b->sub.layerCount <= UINT32_MAX &&
       a->sub.layerCount < UINT32_MAX - b->sub.layerCount) {
      a->sub.layerCount += b->sub.layerCount;
      return true;
   }

   if (a->sub.baseArrayLayer != b->sub.baseArrayLayer ||
       a->sub.layerCount != b->sub.layerCount)
      return false;

   /* Source-plane copies finish before transcoding begins. Repeating the
    * exact same region would only re-encode unchanged blocks. */
   if (a->offset.x == b->offset.x && a->offset.y == b->offset.y &&
       a->extent.width == b->extent.width && a->extent.height == b->extent.height)
      return true;

   if (a->offset.x == b->offset.x && a->extent.width == b->extent.width &&
       (int64_t)a->offset.y + a->extent.height == b->offset.y &&
       !(b->offset.y % 4) && a->extent.height <= UINT32_MAX - b->extent.height) {
      a->extent.height += b->extent.height;
      return true;
   }

   if (a->offset.y == b->offset.y && a->extent.height == b->extent.height &&
       (int64_t)a->offset.x + a->extent.width == b->offset.x &&
       !(b->offset.x % 4) && a->extent.width <= UINT32_MAX - b->extent.width) {
      a->extent.width += b->extent.width;
      return true;
   }
   return false;
}
