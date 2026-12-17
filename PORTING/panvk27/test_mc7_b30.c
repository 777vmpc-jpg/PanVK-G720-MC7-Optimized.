/* SPDX-License-Identifier: GPL-3.0-or-later
 * Compile against the generated overlay with a fake Vulkan implementation.
 * Exercise both observed 0x2e image shapes and the device lookup boundary. */
#include <assert.h>
#define MC7_CROWD_TEST 1
#include "panvk_mc7_crowd.c"
struct bc_emu_region {
   VkImageSubresourceLayers sub;
   VkOffset3D offset;
   VkExtent3D extent;
};
#include "mc7_bc_regions.h"

static uintptr_t next_handle = 100;
static unsigned copies, barriers, destroyed, passes;
static VkBuffer last_source;
static VkBufferImageCopy last_copy;
static void *mapping;

void panvk_mc7_policy_note(const char *line)
{
   assert(!strstr(line, "guest memory 0x"));
}

#define ALLOC_FN(name,info,type) \
static VkResult new_##name(VkDevice d, const info *i, const VkAllocationCallbacks *a, type *o) \
{ (void)d; (void)i; (void)a; *o = (type)++next_handle; return VK_SUCCESS; }
ALLOC_FN(mem,VkMemoryAllocateInfo,VkDeviceMemory)
ALLOC_FN(img,VkImageCreateInfo,VkImage)
ALLOC_FN(buf,VkBufferCreateInfo,VkBuffer)

static void destroy(VkDevice dev, const VkAllocationCallbacks *a)
{ (void)dev; (void)a; ++destroyed; }
static VkResult map_mem(VkDevice d, const VkMemoryMapInfoKHR *i, void **out)
{ (void)d; (void)i; *out = mapping; return VK_SUCCESS; }
static void unmap_mem(VkDevice d, VkDeviceMemory m)
{ (void)d; (void)m; }
static VkResult bind_mem(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize off)
{ (void)d; (void)b; (void)m; (void)off; return VK_SUCCESS; }
static void copy_buf(VkCommandBuffer cb, VkBuffer s, VkBuffer d, uint32_t n, const VkBufferCopy *r)
{ (void)cb; (void)s; (void)d; (void)n; (void)r; }
static void begin(VkCommandBuffer cb, const VkRenderingInfo *ri)
{ (void)cb; (void)ri; ++passes; }
static void upload(VkCommandBuffer cb, VkBuffer b, VkImage im, VkImageLayout layout,
                   uint32_t n, const VkBufferImageCopy *r)
{
   (void)cb; (void)im;
   assert(layout == VK_IMAGE_LAYOUT_GENERAL && n);
   ++copies; last_source = b; last_copy = r[0];
}
static void barrier(VkCommandBuffer cb, VkPipelineStageFlags s, VkPipelineStageFlags d,
                    VkDependencyFlags f, uint32_t n, const VkMemoryBarrier *m,
                    uint32_t nb, const VkBufferMemoryBarrier *b, uint32_t ni, const VkImageMemoryBarrier *i)
{
   (void)cb; (void)s; (void)d; (void)f; (void)nb; (void)b; (void)ni; (void)i;
   assert(n == 1 && m);
   ++barriers;
}
static PFN_vkVoidFunction lookup(VkDevice dev, const char *name)
{
   (void)dev;
#define PROC(k, f) if (!strcmp(name, "vk" #k)) return (PFN_vkVoidFunction)f
   PROC(AllocateMemory, new_mem);
   PROC(CreateImage, new_img);
   PROC(CreateBuffer, new_buf);
   PROC(MapMemory2KHR, map_mem);
   PROC(UnmapMemory, unmap_mem);
   PROC(BindBufferMemory, bind_mem);
   PROC(CmdCopyBuffer, copy_buf);
   PROC(CmdBeginRendering, begin);
   PROC(CmdCopyBufferToImage, upload);
   PROC(CmdPipelineBarrier, barrier);
#undef PROC
   return NULL;
}

static void exercise(unsigned rows)
{
   VkDevice dev = (VkDevice)(uintptr_t)0x200;
   VkCommandBuffer cb = (VkCommandBuffer)(uintptr_t)0x310;
   PFN_vkGetDeviceProcAddr get = lookup, other = lookup;
   PFN_vkDestroyDevice end = destroy, other_end = destroy;
   assert(!clearenv());
   mc7_install_procs(dev,&get,&end);
   assert(get == lookup);
   setenv("DM_TEMP","/tmp" MC7_PVK_TITLE_FC,1);
   setenv("DM_BUILD_COMMIT","unknown",1);
   mc7_install_procs(dev,&get,&end);
   assert(get == lookup);
   setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1);
   setenv("MC7_PANVK_POLICY","0",1);
   mc7_install_procs(dev,&get,&end);
   assert(get == lookup);
   unsetenv("MC7_PANVK_POLICY");
   mc7_install_procs(dev,&get,&end);
   assert(get == crowd_lookup && end == crowd_destroy_device);
   mc7_install_procs((VkDevice)(uintptr_t)0x300,&other,&other_end);
   assert(other == lookup && other_end == destroy);
#define FN(f) ((PFN_vk##f)get(dev,"vk" #f))
   assert(!FN(CmdCopyBuffer2) && FN(MapMemory2KHR));
   assert(!get(dev,"vkMapMemory2") && !get(dev,"vkUnknown"));
   const size_t pitch = 16384u * 16, bytes = pitch * rows;
   const size_t base = 0x20000, total = base + bytes;
   uint8_t *pool = calloc(1,total), *scratch = calloc(1,bytes);
   assert(pool && scratch);

   VkImageCreateInfo ci = {.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .format=VK_FORMAT_R32G32B32A32_SFLOAT, .imageType=VK_IMAGE_TYPE_2D,
      .extent={16384,rows,1}, .samples=VK_SAMPLE_COUNT_1_BIT, .mipLevels=1, .arrayLayers=1,
      .usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT};
   VkImage im;
   VkImageCreateInfo bad = ci; bad.format = VK_FORMAT_R32_SFLOAT;
   assert(!FN(CreateImage)(dev,&bad,NULL,&im));
   bad = ci; bad.extent.height = 32;
   assert(!FN(CreateImage)(dev,&bad,NULL,&im));
   bad = ci; bad.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
   assert(!FN(CreateImage)(dev,&bad,NULL,&im));
   assert(!mc7_tm_nimg);
   assert(!FN(CreateImage)(dev,&ci,NULL,&im) && mc7_tm_nimg == 1);
   VkDeviceMemory mem[2];
   VkBuffer buf[2];
   for (unsigned k=0; k<2; ++k) {
      size_t n = k ? bytes : total;
      VkMemoryAllocateInfo ai = {.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=n};
      VkBufferCreateInfo bi = {.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size=n,
         .usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT};
      assert(!FN(AllocateMemory)(dev,&ai,NULL,&mem[k]));
      assert(!FN(CreateBuffer)(dev,&bi,NULL,&buf[k]));
      assert(!FN(BindBufferMemory)(dev,buf[k],mem[k],0));
      mapping = k ? scratch : pool;
      void *p;
      VkMemoryMapInfoKHR mi = {.sType=VK_STRUCTURE_TYPE_MEMORY_MAP_INFO_KHR,.memory=mem[k],
         .size=VK_WHOLE_SIZE,.flags=k ? 0 : VK_MEMORY_MAP_PLACED_BIT_EXT};
      assert(!FN(MapMemory2KHR)(dev,&mi,&p) && p == mapping);
      assert(!mc7_tm_ptr((uintptr_t)buf[k],n-4,5,NULL));
   }
   uint32_t x = 137;
   for (size_t i=0;i<bytes;i++) {
      x ^= x << 13; x ^= x >> 17; x ^= x << 5;
      scratch[i] = x;
   }
   VkBufferCopy c = {.srcOffset=0x4000, .dstOffset=base+0x4000, .size=0x10000};
   FN(CmdCopyBuffer)(cb,buf[1],buf[0],1,&c);
   memcpy(pool+base,scratch,bytes);
   VkBufferImageCopy r = {.bufferRowLength=16384,
      .imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={16384,rows,1}};
   for (unsigned a=0; a<2; ++a)
      FN(CmdCopyBufferToImage)(cb,buf[1],im,VK_IMAGE_LAYOUT_GENERAL,1,&r);
   assert(mc7_tm_imgs[0].base == pool+base && last_source == buf[0]);
   unsigned before = copies, prev = barriers;
   VkRenderingInfo ri = {.sType=VK_STRUCTURE_TYPE_RENDERING_INFO};
   FN(CmdBeginRendering)(cb,&ri);
   assert(copies == before && barriers == prev);
   c.dstOffset = base+pitch+1024;
   c.size = rows == 34 ? 0x29a00 : 0x1b600;
   FN(CmdCopyBuffer)(cb,buf[1],buf[0],1,&c);
   ri.flags = VK_RENDERING_RESUMING_BIT;
   FN(CmdBeginRendering)(cb,&ri);
   assert(copies == before);
   ri.flags = 0;
   FN(CmdBeginRendering)(cb,&ri);
   assert(copies == before+1 && barriers == prev+2 && last_source == buf[0]);
   assert(last_copy.bufferOffset == c.dstOffset && last_copy.imageOffset.y == 1 &&
          last_copy.imageOffset.x == 64 && last_copy.imageExtent.width == c.size/16);
   FN(CmdCopyBuffer)(cb,buf[1],buf[0],1,&c);
   FN(UnmapMemory)(dev,mem[0]);
   FN(CmdBeginRendering)(cb,&ri);
   assert(copies == before+1 && !mc7_tm_imgs[0].base);
   end(dev,NULL);
   assert(!owner && !mc7_tm_nimg && !mc7_tm_mem_count && !mc7_tm_buf_count);
   free(scratch); free(pool);
#undef FN
}

static void strips(void)
{
   struct bc_emu_region a = {{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{64,4,1}};
   for (int y=4;y<1024;y+=4) {
      struct bc_emu_region b = a;
      b.offset.y=y; b.extent.height=4;
      assert(mc7_bc_join(&a,&b));
   }
   assert(a.extent.height==1024);
   struct bc_emu_region b=a;
   b.offset.x=68; assert(!mc7_bc_join(&a,&b));
   b.offset.x=60; assert(!mc7_bc_join(&a,&b));
   b.offset.x=64; b.sub.mipLevel=1; assert(!mc7_bc_join(&a,&b));
   b.sub.mipLevel=0; b.sub.baseArrayLayer=1; assert(!mc7_bc_join(&a,&b));
   b.sub.baseArrayLayer=0; assert(mc7_bc_join(&a,&b) && a.extent.width==128);
}

int main(void)
{
   strips();
   exercise(34); exercise(14);
   assert(destroyed == 2 && passes == 8);
   puts("b30 BC strips + P47/P53 FC match RGBA32F rows and device isolation PASS");
   return 0;
}
