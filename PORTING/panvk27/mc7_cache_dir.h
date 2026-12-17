/* SPDX-License-Identifier: MIT
 * Keep Mesa's shader cache in the Android application's persistent private
 * files directory, not a launcher TMPDIR which can be erased on every boot.
 * This only chooses a directory; Mesa manages its build-ID/GPU cache keys.
 */
#pragma once

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static inline bool
mc7_cache_package(const char *process, char *package, size_t cap)
{
   if (!process || !package || cap < 2)
      return false;
   size_t n = 0;
   bool dot = false, component_start = true;
   for (; process[n] && process[n] != ':'; ++n) {
      unsigned char c = process[n];
      if (n + 1 >= cap)
         return false;
      bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
      if (c == '.') {
         if (component_start)
            return false;
         dot = true;
         component_start = true;
      } else if (letter || c == '_' || (!component_start && c >= '0' && c <= '9')) {
         component_start = false;
      } else {
         return false;
      }
   }
   if (!dot || component_start)
      return false;
   memcpy(package, process, n);
   package[n] = '\0';
   return true;
}

/* Never follow the files directory or destination as a symlink. Only the
 * running app UID is allowed. No chmod/chown, external storage or root. */
static inline bool
mc7_cache_create(const char *files, uid_t app_uid, char *out, size_t cap)
{
   const char leaf[] = "mc7-panvk-shaders";
   int n = snprintf(out, cap, "%s/%s", files, leaf);
   if (n < 0 || (size_t)n >= cap)
      return false;

   int parent = open(files, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
   if (parent < 0)
      return false;
   struct stat st;
   bool ok = fstat(parent, &st) == 0 && st.st_uid == app_uid &&
             !(st.st_mode & 0022);
   if (ok && mkdirat(parent, leaf, 0700) != 0 && errno != EEXIST)
      ok = false;
   if (ok) {
      int fd = openat(parent, leaf, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
      ok = fd >= 0;
      if (ok) {
         ok = fstat(fd, &st) == 0 && st.st_uid == app_uid &&
              !(st.st_mode & 0077) && faccessat(parent, leaf, W_OK | X_OK, 0) == 0;
         close(fd);
      }
   }
   close(parent);
   return ok;
}

static inline bool
mc7_android_cache_dir(char *out, size_t cap)
{
   uid_t uid = getuid();
   /* Android's first app UID in each user range is 10000. */
   if (uid % 100000 < 10000)
      return false;
   char process[256], package[256], files[512];
   int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
   if (fd < 0)
      return false;
   ssize_t n = read(fd, process, sizeof(process) - 1);
   close(fd);
   if (n <= 0 || (size_t)n == sizeof(process) - 1)
      return false;
   process[n] = '\0';
   if (!mc7_cache_package(process, package, sizeof(package)))
      return false;
   int len = snprintf(files, sizeof(files), "/data/user/%u/%s/files",
                      (unsigned)(uid / 100000), package);
   return len > 0 && (size_t)len < sizeof(files) &&
          mc7_cache_create(files, uid, out, cap);
}
