#!/usr/bin/env python3
"""R94: resolve the MT6899 MEM_IMPORT cookie through its persistent mmap."""
from pathlib import Path
import sys
p = Path(sys.argv[1]) / "src/panfrost/lib/kmod/kbase_kmod.c"
s = p.read_text()
start = s.index("kbase_kmod_import_dmabuf(struct pan_kmod_dev *dev,")
end = s.index("\nstatic struct pan_kmod_bo *\nkbase_kmod_bo_alloc_dmabuf(", start)
part = s[start:end]
def change(old, new):
    global part
    if part.count(old) != 1:
        raise SystemExit(f"R94 anchor mismatch: {old[:100]!r}")
    part = part.replace(old, new, 1)

change("""   /* SAME_VA and NEED_MMAP are different contracts. SAME_VA returns a
    * cookie whose mmap address is also the GPU VA. NEED_MMAP returns a real
    * GPU VA and requires a separate CPU mapping. Keep the distinction: it
    * controls the GPU address passed to PanVK and whether MEM_FREE is needed. */
   const bool same_va = (req.out.flags & BASE_MEM_SAME_VA) != 0;
   const bool need_mmap = (req.out.flags & BASE_MEM_NEED_MMAP) != 0;""",
"""   /* MT6899 CSF 1.30 returns NEED_MMAP without SAME_VA for a cookie.
    * R93 recorded cookie 0x41000, flags 0x4540f and a GPU translation
    * fault at that exact address. Resolve the cookie, not its numeric
    * value, into the persistent GPU mapping. Retain the old contract
    * for non-cookie returns on other DDKs. */
   const bool need_mmap = (req.out.flags & BASE_MEM_NEED_MMAP) != 0;
   const bool mc7 = kbase_dev->is_csf &&
      dev->props.gpu_id == 0xc8700010 &&
      __builtin_popcountll(dev->props.shader_present) == 7;
   const bool cookie = mc7 && need_mmap &&
      req.out.gpu_va >= 64 * page_size &&
      req.out.gpu_va < 128 * page_size &&
      req.out.gpu_va % page_size == 0;
   const bool same_va = (req.out.flags & BASE_MEM_SAME_VA) != 0 || cookie;""")
change("""      } else if (same_va && !need_mmap && req.out.va_pages > 0 &&""",
"""      } else if (same_va && req.out.va_pages > 0 &&""")
change("""   /* For NEED_MMAP, gpu_mapping is only the CPU view; the kernel-returned
    * req.out.gpu_va remains the address used by GPU submissions and MEM_SYNC. */
   kbase_bo->gpu_va = same_va ? (uintptr_t)kbase_bo->gpu_mapping
                              : req.out.gpu_va;""",
"""   /* Cookie imports have free-on-unmap lifetime, like SAME_VA. The
    * separate dma-buf CPU alias is not the GPU address. */
   kbase_bo->gpu_va = same_va ? (uintptr_t)kbase_bo->gpu_mapping
                              : req.out.gpu_va;
   if (cookie) {
      if (kbase_bo->gpu_va < 128 * page_size ||
          kbase_bo->gpu_va % page_size) {
         mesa_loge("R94: invalid resolved MC7 import address");
         if (kbase_bo->owns_cpu_mapping && kbase_bo->cpu_ptr &&
             kbase_bo->cpu_ptr != kbase_bo->gpu_mapping)
            munmap(kbase_bo->cpu_ptr, bo_size);
         goto err_unmap_gpu;
      }
      mesa_logi_once("R94: MC7 NEED_MMAP cookie resolved via retained kbase mmap");
   }""")
p.write_text(s[:start] + part + s[end:])
print("R94: MC7 cookie resolution and matching free-on-unmap lifetime applied")
