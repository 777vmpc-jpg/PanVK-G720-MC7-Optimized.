#!/usr/bin/env python3
"""MC7-only conservative CSF cache/submit recovery, applied after RC4 ports."""
from pathlib import Path
import sys

root = Path(sys.argv[1])
def edit(rel, pairs):
    p = root / rel
    src = p.read_text()
    for old, new in pairs:
        if src.count(old) != 1:
            raise SystemExit(f"{rel}: expected exactly one anchor: {old[:120]!r}; found {src.count(old)}")
        src = src.replace(old, new, 1)
    p.write_text(src)

edit("src/panfrost/lib/kmod/kbase_kmod.c", [
    ('''   if (!kbase_dev->is_csf && pan_arch(dev->props.gpu_id) == 9 &&
       !kbase_bo->cpu_gpu_coherent && kbase_bo->cpu_ptr &&
''',
     '''   /* R93: the same non-coherent dma-heap mapping problem can occur
    * on MT6899/G720 CSF. Restrict the new path to internal allocations on
    * the exact MC7; external AHB/import ownership remains unchanged. */
   const bool mc7_csf_import_sync =
      kbase_dev->is_csf && dev->props.gpu_id == 0xc8700010 &&
      __builtin_popcountll(dev->props.shader_present) == 7 &&
      !external_import &&
      debug_get_bool_option("PANVK_MC7_CSF_IMPORT_SYNC", true);
   if (((!kbase_dev->is_csf && pan_arch(dev->props.gpu_id) == 9) ||
        mc7_csf_import_sync) &&
       !kbase_bo->cpu_gpu_coherent && kbase_bo->cpu_ptr &&
'''),
    ('''   simple_mtx_unlock(&kd->nc_lock);
}

bool
kbase_kmod_wait_atom''',
     '''   simple_mtx_unlock(&kd->nc_lock);
}

bool
kbase_kmod_wait_atom'''),
])
edit("src/panfrost/vulkan/csf/panvk_vX_gpu_queue.c", [
    ('''   struct panvk_gpu_queue *queue = submit->queue;
   VkResult result;

   // struct pandecode_context''',
     '''   struct panvk_gpu_queue *queue = submit->queue;
   VkResult result;
   const bool mc7 = dev->kmod.dev->props.gpu_id == 0xc8700010 &&
      __builtin_popcountll(dev->kmod.dev->props.shader_present) == 7;
   const bool mc7_safe = mc7 &&
      debug_get_bool_option("PANVK_MC7_CSF_SAFE_SUBMIT", true);

   // struct pandecode_context'''),
    ('''      if (!kbase_gpu_waits_disabled() && wait->wait_value == 0 &&
''',
     '''      /* R93: resolve same-queue binary semaphore waits on the CPU
       * for this compatibility profile; never discard dependencies. */
      if (!mc7_safe && !kbase_gpu_waits_disabled() && wait->wait_value == 0 &&
'''),
    ('''   pan_kmod_flush_bo_map_syncs(dev->kmod.dev);

   uint32_t touched = 0;
''',
     '''   pan_kmod_flush_bo_map_syncs(dev->kmod.dev);

   /* The imported-memory list was formerly populated only for JM v9.
    * Reuse its existing exporter cache-clean mechanism on MC7. Only
    * non-coherent, CPU-mapped, non-WB internal dma-heap BOs enter it. */
   if (mc7 && debug_get_bool_option("PANVK_MC7_CSF_IMPORT_SYNC", true)) {
      kbase_kmod_jm_clean_imports(dev->kmod.dev);
      kbase_gpu_wmb();
   }

   uint32_t touched = 0;
'''),
    ('''                                       qsubmit->latest_flush,
                                       submit->phys_dev->kmod.dev->props.gpu_id,
''',
     '''                                       mc7_safe ? 0 : qsubmit->latest_flush,
                                       submit->phys_dev->kmod.dev->props.gpu_id,
'''),
])
# Eliminate a concurrent pipeline compile during first-frame isolation on the
# exact NXNative build; keep the persistent Mesa shader cache enabled.
edit("src/panfrost/vulkan/panvk_physical_device.c", [
    ('''      setenv("DM_VK_PREWARM", "1", 0);
''',
     '''      setenv("DM_VK_PREWARM", "0", 1);
'''),
    ('''MC7 R92 stability profile:''',
     '''MC7 R93 CSF recovery profile:'''),
])
print("R93: scoped DMA-BUF coherency, CPU semaphore waits, flush-id reset and cold prewarm isolation applied")
