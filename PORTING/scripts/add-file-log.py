#!/usr/bin/env python3
"""Copy PanVK's swapchain and kbase import messages to Download/panvk_diag.txt.

The host log only holds the VkResult; the reason (panvk-wsi-diag stages,
kbase MEM_IMPORT errno) goes to logcat, which the device owner cannot read.
"""
import re
from pathlib import Path

root = Path("source/work/mesa/src")
(root / "util/panvk_filelog.h").write_text(r'''#pragma once
/* Messages of this file also go to Download/panvk_diag.txt (max 4 MiB). */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "util/log.h"

static inline void
panvk_filelog(enum mesa_log_level level, const char *fmt, ...)
{
   char b[1024];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(b, sizeof(b), fmt, ap);
   va_end(ap);
   mesa_log(level, MESA_LOG_TAG, "%s", b);
   int fd = open("/storage/emulated/0/Download/panvk_diag.txt",
                 O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
   if (fd < 0)
      return;
   struct stat st;
   if (!fstat(fd, &st) && st.st_size < (4 << 20)) {
      size_t n = strlen(b);
      ssize_t r = write(fd, b, n);
      if (!n || b[n - 1] != '\n')
         r = write(fd, "\n", 1);
      (void)r;
   }
   close(fd);
}
#undef mesa_logi
#undef mesa_logw
#undef mesa_loge
#define mesa_logi(...) panvk_filelog(MESA_LOG_INFO, __VA_ARGS__)
#define mesa_logw(...) panvk_filelog(MESA_LOG_WARN, __VA_ARGS__)
#define mesa_loge(...) panvk_filelog(MESA_LOG_ERROR, __VA_ARGS__)
''')

for rel in ("panfrost/vulkan/panvk_wsi.c", "panfrost/lib/kmod/kbase_kmod.c",
            "vulkan/runtime/vk_android.c"):
    p = root / rel
    if not p.exists():
        print("skip (missing)", rel)
        continue
    s = p.read_text()
    incs = list(re.finditer(r'^#include [<"].*[>"]\s*$', s, re.M))
    # after the last include that precedes the first function body
    first_brace = s.find("\n{")
    incs = [m for m in incs if first_brace < 0 or m.start() < first_brace]
    assert incs, rel
    at = incs[-1].end()
    s = s[:at] + '\n#include "util/panvk_filelog.h"\n' + s[at:]
    p.write_text(s)
    print("file log:", rel)
