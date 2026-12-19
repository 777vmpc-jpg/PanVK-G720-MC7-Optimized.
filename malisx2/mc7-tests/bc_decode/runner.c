/* Runs bc.spv on lavapipe: argv: spv fmt width height in.bin out.bin tile_shift [src_tile_shift] */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define CK(x) do { VkResult r_ = (x); if (r_) { fprintf(stderr, "%s = %d\n", #x, r_); exit(1); } } while (0)
static void *slurp(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f); void *b = malloc(*n); fread(b, 1, *n, f); fclose(f); return b; }
struct push { uint64_t src, dst, sls, dls; uint32_t srs, drs, dx, dy, w, h, fmt, ts, sx, sy, sts, pad; };
int main(int argc, char **argv) {
   size_t spvn, inn; uint32_t *spv = slurp(argv[1], &spvn); void *in = slurp(argv[5], &inn);
   uint32_t fmt = atoi(argv[2]), w = atoi(argv[3]), h = atoi(argv[4]), ts = atoi(argv[7]), sts = argc > 8 ? atoi(argv[8]) : 0;
   VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_2};
   VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai};
   VkInstance inst; CK(vkCreateInstance(&ici, NULL, &inst));
   uint32_t n = 8; VkPhysicalDevice pds[8]; CK(vkEnumeratePhysicalDevices(inst, &n, pds));
   VkPhysicalDevice pd = pds[0];
   float pr = 1; VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr};
   VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .bufferDeviceAddress = 1};
   VkPhysicalDeviceFeatures2 f2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f12, .features.shaderInt64 = 1};
   VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f2, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci};
   VkDevice dev; CK(vkCreateDevice(pd, &dci, NULL, &dev));
   VkQueue q; vkGetDeviceQueue(dev, 0, 0, &q);
   uint32_t bpp = (fmt == 8 || fmt == 9) ? 8 : 4;
   uint32_t bw = (w + 3) / 4, bh = (h + 3) / 4, bb = (fmt <= 1 || fmt == 4 || fmt == 5) ? 8 : 16;
   uint32_t drs; size_t outn;
   if (ts) { uint32_t tw = (w + 15) / 16, th = (h + 15) / 16; drs = tw * 256 * bpp; outn = (size_t)drs * th; }
   else { drs = w * bpp; outn = (size_t)drs * h; }
   VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(pd, &mp);
   VkBuffer bufs[2]; VkDeviceMemory mems[2]; void *maps[2]; size_t sizes[2] = {inn, outn};
   for (int i = 0; i < 2; i++) {
      VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = sizes[i], .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT};
      CK(vkCreateBuffer(dev, &bci, NULL, &bufs[i]));
      VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, bufs[i], &mr);
      uint32_t t = 0; for (; t < mp.memoryTypeCount; t++) if ((mr.memoryTypeBits >> t & 1) && (mp.memoryTypes[t].propertyFlags & 6) == 6) break;
      VkMemoryAllocateFlagsInfo fi = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, .flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
      VkMemoryAllocateInfo mai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &fi, .allocationSize = mr.size, .memoryTypeIndex = t};
      CK(vkAllocateMemory(dev, &mai, NULL, &mems[i])); CK(vkBindBufferMemory(dev, bufs[i], mems[i], 0));
      CK(vkMapMemory(dev, mems[i], 0, VK_WHOLE_SIZE, 0, &maps[i]));
   }
   memcpy(maps[0], in, inn); memset(maps[1], 0xcd, outn);
   VkBufferDeviceAddressInfo bai = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = bufs[0]};
   struct push p = {0}; p.src = vkGetBufferDeviceAddress(dev, &bai); bai.buffer = bufs[1]; p.dst = vkGetBufferDeviceAddress(dev, &bai);
   p.srs = sts ? (bw + 15) / 16 * 256 * bb : bw * bb; p.sts = sts; p.drs = drs; p.w = w; p.h = h; p.fmt = fmt; p.ts = ts;
   VkShaderModuleCreateInfo smci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = spvn, .pCode = spv};
   VkShaderModule sm; CK(vkCreateShaderModule(dev, &smci, NULL, &sm));
   VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p};
   VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr};
   VkPipelineLayout pl; CK(vkCreatePipelineLayout(dev, &plci, NULL, &pl));
   VkComputePipelineCreateInfo cpci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = sm, .pName = "main"}, .layout = pl};
   VkPipeline pipe; CK(vkCreateComputePipelines(dev, 0, 1, &cpci, NULL, &pipe));
   VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CK(vkCreateCommandPool(dev, &cpi, NULL, &cp));
   VkCommandBufferAllocateInfo cbai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1};
   VkCommandBuffer cb; CK(vkAllocateCommandBuffers(dev, &cbai, &cb));
   VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CK(vkBeginCommandBuffer(cb, &bi));
   vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
   vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p);
   vkCmdDispatch(cb, (bw + 7) / 8, (bh + 7) / 8, 1);
   CK(vkEndCommandBuffer(cb));
   VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb};
   CK(vkQueueSubmit(q, 1, &si, 0)); CK(vkQueueWaitIdle(q));
   FILE *f = fopen(argv[6], "wb"); fwrite(maps[1], 1, outn, f); fclose(f);
   return 0;
}
