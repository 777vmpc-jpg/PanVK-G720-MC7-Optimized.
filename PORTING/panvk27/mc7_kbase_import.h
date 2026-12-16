/* SPDX-License-Identifier: MIT
 * Included in kbase_kmod.c after the kbase UAPI declarations.
 * The MC7 path shares the same import policy for owned dma-bufs and
 * external Android buffers. No change to the flags on direct allocations.
 */
#pragma once

static int
mc7_import(int dev_fd, int *fd, uint64_t original, bool mc7,
           union kbase_ioctl_mem_import *req)
{
   /* On non-IO-coherent G720, use the inner shareable domain for GPU
    * atomics. Keep access, CPU cache and GPU cache bits as requested.
    * The candidate order follows JimVulkan/mali-panvk f434375 (MIT).
    * Only retry an unsupported flag combination, never OOM or an invalid fd.
    */
   const uint64_t local =
      (original & ~(BASE_MEM_COHERENT_SYSTEM | BASE_MEM_IMPORT_SHARED)) |
      BASE_MEM_COHERENT_LOCAL | BASE_MEM_SAME_VA;
   const uint64_t choices[] = { local | BASE_MEM_IMPORT_SHARED, local, original };
   const unsigned long requests[] = { KBASE_IOCTL_MEM_IMPORT, KBASE_IOCTL_MEM_IMPORT_40 };
   unsigned abi = 0;
   for (unsigned i = mc7 ? 0 : 2; i < 3; i++) {
      int ret;
      do {
         /* ioctl returns data through the same union, including on some
          * failures. Rebuild the full payload before every attempt. */
         memset(req, 0, sizeof(*req));
         req->in.flags = choices[i];
         req->in.phandle = (uintptr_t)fd;
         req->in.type = BASE_MEM_IMPORT_TYPE_UMM;
         ret = pan_kmod_ioctl(dev_fd, requests[abi], req);
         if (!ret || errno != ENOTTY || abi == 1)
            break;
         abi = 1;
      } while (true);
      if (!ret) {
         if (mc7 && i == 2) {
            static unsigned warned;
            if (!p_atomic_xchg(&warned, 1))
               mesa_logw("MC7: kbase refused local dma-buf imports, using legacy flags");
         }
         return 0;
      }
      if (errno != EINVAL)
         return ret;
   }
   return -1;
}
