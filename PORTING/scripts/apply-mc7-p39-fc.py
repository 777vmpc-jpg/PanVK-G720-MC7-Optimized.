#!/usr/bin/env python3
"""Port P38 host defaults to native PanVK, without vendor HAL code."""
from pathlib import Path
import sys
root = Path(sys.argv[1])
p = root / "src/panfrost/vulkan/panvk_physical_device.c"
s = p.read_text()
# The previous exact cache-init call is not stable across RC4 patches.
# Storage64 assignment is guaranteed unique by the successful preceding
# set-mc7-storage-alignment.py CI step. Insert AFTER its statement, so
# neither an unbraced if nor the physical-device property init is changed.
anchor = "device->vk.properties.minStorageBufferOffsetAlignment = 64;"
if s.count(anchor) != 1:
    raise SystemExit("P39R2 expected exactly one verified Storage64 assignment")
pos = s.index(anchor) + len(anchor)
if s[pos:s.find("\n", pos) if "\n" in s[pos:] else len(s)].strip():
    raise SystemExit("P39R2 unexpected trailing storage assignment content")

block = r'''
#if DETECT_OS_ANDROID
   /* P39: FC-only P38 policy, native Mesa path. No proprietary dispatch.
    * Only reviewed host gets memory tuning and conservative async controls.
    * Explicit launcher overrides for ordinary performance knobs are retained. */
   const char *p39_temp = getenv("DM_TEMP");
   const char *p39_title = p39_temp ? strstr(p39_temp, "/0100C49025D3E000") : NULL;
   const char *p39_opt = getenv("MC7_FC_FRAME");
   if (mc7_storage64 && p39_title &&
       (p39_title[17] == '\0' || p39_title[17] == '/') &&
       (!p39_opt || strcmp(p39_opt, "0"))) {
      const char *rev = getenv("DM_BUILD_COMMIT");
      if (rev && *rev) {
         const bool exact = !strcmp(rev, "663e598b3c93");
         setenv("DM_VK_ADPF", "1", 0);
         setenv("DM_VK_ADPF_PIPELINE", "1", 0);
         setenv("DM_VK_ADPF_GPU", "1", 0);
         setenv("DM_VK_ENC_BATCH", "8192", 0);
         setenv("DM_VK_ENC_TAIL", "32768", 0);
         setenv("DM_VK_TEX_RETYPE", "1", 0);
         setenv("DM_VK_IMG_RETYPE", "1", 0);
         setenv("DM_VK_PACE_LOG", "5000", 0);
         setenv("DM_THERMAL_CAP", "1", 0);
         if (exact) {
            /* P38 measured severe memory pressure. Use bounded startup
             * budgets and keep the host's working-set and fence checks. */
            unsigned long avail = 0;
            FILE *f = fopen("/proc/meminfo", "r");
            if (f) {
               char line[128];
               while (fgets(line, sizeof(line), f))
                  if (sscanf(line, "MemAvailable: %lu kB", &avail) == 1)
                     break;
               fclose(f);
            }
            avail /= 1024;
            setenv("DM_VK_IMG_RESERVE_MB", avail >= 3072 ? "896" : "1024", 0);
            setenv("DM_VK_UPLOAD_BATCH_MB", avail >= 3072 ? "24" : "16", 0);
            setenv("DM_VK_UPLOAD_INFLIGHT_MB", avail >= 3072 ? "64" : avail >= 1536 ? "48" : "32", 0);
            setenv("DM_VK_PREWARM_MAX", avail >= 3072 ? "3072" : avail >= 1536 ? "2048" : "1024", 0);
            setenv("DM_VK_PREWARM", "1", 0);
            setenv("DM_VK_PREWARM_OVERLAP", "0", 0);
            setenv("DM_VK_PSO_SLOTS", "1", 0);
            setenv("DM_VK_PRUNE_MS", "3", 0);
            setenv("DM_VK_IMG_PSI", "1", 0);
            setenv("DM_VK_ENC_SPIN", "25", 0);
            /* Do not force the encoder on a different backend.
             * Do not skip missing draws; keep pipeline correctness. */
            setenv("DM_VK_PSO_ASYNC", "0", 1);
            setenv("DM_VK_CS_ASYNC", "0", 1);
            const char *crowd = getenv("MC7_FC_CROWD_MEMO_OFF");
            setenv("DM_VK_TEX_MEMO", crowd && !strcmp(crowd, "1") ? "0" : "1", 0);
            mesa_logi("MC7 P39 FC memory: avail=%lu MiB reserve=%s upload=%s/%s prewarm=%s",
                      avail, getenv("DM_VK_IMG_RESERVE_MB"), getenv("DM_VK_UPLOAD_BATCH_MB"),
                      getenv("DM_VK_UPLOAD_INFLIGHT_MB"), getenv("DM_VK_PREWARM_MAX"));
         }
         mesa_logi("MC7 P39 FC host=%s mode=%s ADPF=%s encoder batch=%s tail=%s; native PanVK",
                   rev, exact ? "reviewed" : "portable", getenv("DM_VK_ADPF_PIPELINE"),
                   getenv("DM_VK_ENC_BATCH"), getenv("DM_VK_ENC_TAIL"));
      }
   }
#endif
'''
if "MC7 P39 FC host=" in s or "const bool mc7_storage64" not in s[:pos]:
    raise SystemExit("P39R2 unexpected MC7 scope")
s = s[:pos] + "\n" + block + s[pos:]
if "#include <stdio.h>" not in s:
    s = "#include <stdio.h>\n" + s
assert s.count(anchor) == 1
assert s.count("MC7 P39 FC host=") == 1
p.write_text(s)
print("P39 native PanVK: FC host options, pressure-aware budgets, no vendor HAL or API spoof.")
