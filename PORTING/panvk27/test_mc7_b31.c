/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <vulkan/vulkan.h>

struct bc_emu_region {
   VkImageSubresourceLayers sub;
   VkOffset3D offset;
   VkExtent3D extent;
};

#include "mc7_bc_regions.h"
#include "mc7_bc_views.h"
#include "mc7_cache_dir.h"

static void
test_layers(void)
{
   struct bc_emu_region a = {
      {VK_IMAGE_ASPECT_COLOR_BIT, 2, 3, 2}, {4, 8, 0}, {32, 32, 1}
   };
   struct bc_emu_region b = a;
   assert(mc7_bc_join(&a, &b) && a.sub.layerCount == 2 && a.extent.width == 32);
   b.sub.baseArrayLayer = 5;
   assert(mc7_bc_join(&a, &b) && a.sub.layerCount == 4);
   b.sub.baseArrayLayer = 7; b.sub.layerCount = 1;
   assert(mc7_bc_join(&a, &b) && a.sub.layerCount == 5);
   b.sub.baseArrayLayer = 9;
   assert(!mc7_bc_join(&a, &b)); /* gap */
   b.sub.baseArrayLayer = 8; b.offset.x = 8;
   assert(!mc7_bc_join(&a, &b)); /* different rectangle */
   b.offset.x = 4; b.sub.mipLevel = 3;
   assert(!mc7_bc_join(&a, &b)); /* different mip */
   b.sub.mipLevel = 2; b.sub.layerCount = VK_REMAINING_ARRAY_LAYERS;
   assert(!mc7_bc_join(&a, &b)); /* ambiguous range */
   assert(a.sub.layerCount == 5);
   a.sub.baseArrayLayer = UINT32_MAX - 1; a.sub.layerCount = 1;
   b = a; b.sub.baseArrayLayer = UINT32_MAX;
   assert(!mc7_bc_join(&a, &b)); /* overflow */
}

static void
test_views(void)
{
   struct mc7_bc_view_cache cache = {0};
   struct mc7_bc_view_key key = {3, 5, 2};
   VkImageView load, store;
   assert(!mc7_bc_view_lookup(&cache, key, &load, &store));
   mc7_bc_view_insert(&cache, key, (VkImageView)(uintptr_t)1, (VkImageView)(uintptr_t)2);
   assert(mc7_bc_view_lookup(&cache, key, &load, &store));
   assert(load == (VkImageView)(uintptr_t)1 && store == (VkImageView)(uintptr_t)2);
   assert(!mc7_bc_view_lookup(&cache, (struct mc7_bc_view_key){3, 5, 1}, &load, &store));
   assert(!mc7_bc_view_lookup(&cache, (struct mc7_bc_view_key){3, 6, 2}, &load, &store));
   assert(!mc7_bc_view_lookup(&cache, (struct mc7_bc_view_key){4, 5, 2}, &load, &store));
   for (uint32_t i = 0; i < MC7_BC_VIEW_CACHE_SIZE; i++)
      mc7_bc_view_insert(&cache, (struct mc7_bc_view_key){100+i, 0, 1},
                         (VkImageView)(uintptr_t)(10+i), (VkImageView)(uintptr_t)(20+i));
   assert(!mc7_bc_view_lookup(&cache, key, &load, &store));
   assert(mc7_bc_view_lookup(&cache, (struct mc7_bc_view_key){100, 0, 1}, &load, &store));
   assert(load == (VkImageView)(uintptr_t)10 && store == (VkImageView)(uintptr_t)20);
}

static void
test_cache(void)
{
   char package[256], dir[512], target[512];
   assert(mc7_cache_package("dev.nxnative.android.peanuts:game", package, sizeof(package)));
   assert(!strcmp(package, "dev.nxnative.android.peanuts"));
   assert(!mc7_cache_package("../../etc", package, sizeof(package)));
   assert(!mc7_cache_package("dev..example", package, sizeof(package)));
   assert(!mc7_cache_package("dev.example.", package, sizeof(package)));
   assert(!mc7_cache_package("dev.2example", package, sizeof(package)));
   assert(!mc7_cache_package("dev.example", package, 3));
   assert(!mc7_cache_package("native", package, sizeof(package)));
   char path[] = "/tmp/mc7-b31-XXXXXX";
   assert(mkdtemp(path));
   assert(mc7_cache_create(path, getuid(), dir, sizeof(dir)));
   assert(mc7_cache_create(path, getuid(), target, sizeof(target)));
   assert(!strcmp(dir, target));
   struct stat st;
   assert(!stat(dir, &st) && S_ISDIR(st.st_mode) && (st.st_mode & 0777) == 0700);
   assert(!mc7_cache_create(path, getuid()+1, target, sizeof(target)));
   assert(!mc7_cache_create(path, getuid(), target, 2));
   assert(!rmdir(dir));
   assert(!symlink("/tmp", dir));
   assert(!mc7_cache_create(path, getuid(), target, sizeof(target)));
   assert(!unlink(dir));
   assert(!rmdir(path));
}

int main(void)
{
   test_layers();
   test_views();
   test_cache();
   puts("b31 layer batching, bounded meta-view cache, persistent private cache PASS");
   return 0;
}
