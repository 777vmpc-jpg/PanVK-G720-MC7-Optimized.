/* SPDX-License-Identifier: MIT
 *
 * MC7 PanVK27 G720: applies the Peanuts Native host profile of MC7 b23 when
 * libvulkan_panfrost.so is loaded (see mc7_panvk_policy.h), and writes one
 * short text file next to the b23 driver's logs (Download, then
 * Download/MC7-Logs, then the title's temp directory) with what was set.
 * It also points Mesa's own log (warnings and errors, GPU faults included)
 * at a file there, unless MESA_LOG_FILE is already given.
 * The file holds switch names and values, the host revision and the title
 * name: no paths, game data or personal data.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifdef __ANDROID__
#include <android/api-level.h>
#endif

#include "mc7_panvk_policy.h"

#define MC7_PVK_NAME "MC7 PanVK27 G720 b24"

static unsigned
mc7_pvk_meminfo_mib(const char *field)
{
   FILE *fp = fopen("/proc/meminfo", "re");
   if (!fp)
      return 0;
   char line[160];
   unsigned long kb = 0;
   const size_t len = strlen(field);
   while (fgets(line, sizeof(line), fp)) {
      if (!strncmp(line, field, len) && line[len] == ':') {
         if (sscanf(line + len + 1, "%lu", &kb) != 1)
            kb = 0;
         break;
      }
   }
   fclose(fp);
   return (unsigned)(kb / 1024ul);
}

/* The process name, letters, digits, '.', '-' and '_' only. */
static void
mc7_pvk_app(char *app, size_t cap)
{
   int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
   ssize_t n = fd >= 0 ? read(fd, app, cap - 1) : -1;
   if (fd >= 0)
      close(fd);
   if (n <= 0) {
      snprintf(app, cap, "unknown");
      return;
   }
   app[n] = '\0';
   for (size_t i = 0; app[i]; i++) {
      unsigned char ch = (unsigned char)app[i];
      if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '.' || ch == '-' || ch == '_'))
         app[i] = '_';
   }
   if (!app[0])
      snprintf(app, cap, "unknown");
}

static int
mc7_pvk_open_in(const char *dir, const char *name)
{
   int d = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
   if (d < 0)
      return -1;
   int fd = openat(d, name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0644);
   close(d);
   return fd;
}

static void
mc7_pvk_out(int fd, const char *fmt, ...)
{
   char buf[512];
   va_list ap;
   va_start(ap, fmt);
   int n = vsnprintf(buf, sizeof(buf), fmt, ap);
   va_end(ap);
   if (n <= 0)
      return;
   size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
   ssize_t w = write(fd, buf, len);
   (void)w;
}

static const char *
mc7_pvk_title_name(const struct mc7_pvk_policy *p)
{
   return p->fc ? "FC 27" : p->db ? "Sparking! ZERO" : p->hogwarts ? "Hogwarts Legacy" :
          p->w3 ? "The Witcher 3" : p->totk ? "TOTK" : p->ds2 ? "DS2" : "other";
}

static void
mc7_pvk_write_log(const struct mc7_pvk_policy *p)
{
   char app[128] = {0}, date[32] = {0}, name[256], mesa_name[256];
   time_t now = time(NULL);
   struct tm tm;
   memset(&tm, 0, sizeof(tm));
   localtime_r(&now, &tm);
   strftime(date, sizeof(date), "%Y%m%d-%H%M%S", &tm);
   mc7_pvk_app(app, sizeof(app));
   snprintf(name, sizeof(name), "mc7_panvk_%s_%s_%ld.txt", app, date, (long)getpid());
   snprintf(mesa_name, sizeof(mesa_name), "mc7_panvk_mesa_%s_%s_%ld.txt", app, date, (long)getpid());

   static const char *const dirs[] = {
      "/storage/emulated/0/Download",
      "/storage/emulated/0/Download/MC7-Logs",
   };
   const char *dir = NULL;
   int fd = -1;
   for (unsigned i = 0; i < sizeof(dirs) / sizeof(dirs[0]) && fd < 0; i++) {
      if (i == 1)
         (void)mkdir(dirs[i], 0755);
      fd = mc7_pvk_open_in(dirs[i], name);
      if (fd >= 0)
         dir = dirs[i];
   }
   const char *temp = getenv("DM_TEMP");
   if (fd < 0 && temp && temp[0] == '/' && strlen(temp) < 900) {
      fd = mc7_pvk_open_in(temp, name);
      if (fd >= 0)
         dir = temp;
   }
   if (fd < 0)
      return;

   /* Mesa's own log: warnings and errors (GPU faults among them) to a file
    * beside this one, unless the user chose a log already. */
   char mesa_path[1200];
   bool mesa_file = false;
   if (!getenv("MESA_LOG_FILE") && !getenv("MESA_LOG_FILE_AUTO") && !getenv("MESA_LOG")) {
      int n = snprintf(mesa_path, sizeof(mesa_path), "%s/%s", dir, mesa_name);
      if (n > 0 && (size_t)n < sizeof(mesa_path)) {
         setenv("MESA_LOG_FILE", mesa_path, 0);
         setenv("MESA_LOG_LEVEL", "warning", 0);
         mesa_file = true;
      }
   }

   const char *build = getenv("DM_BUILD_COMMIT");
   char rev[16];
   snprintf(rev, sizeof(rev), "%.12s", build && *build ? build : "unset");
   mc7_pvk_out(fd, MC7_PVK_NAME " | Mesa 27.0.0-devel PanVK (mali-panvk f434375)\n");
   mc7_pvk_out(fd, "app=%s time=%s pid=%ld\n", app, date, (long)getpid());
   mc7_pvk_out(fd, "host=%s native022=%d native021=%d title=%s sdk=%d avail_mib=%u total_mib=%u\n",
               rev, p->host022, p->host021, mc7_pvk_title_name(p), p->sdk, p->avail_mib,
               p->total_mib);
   for (unsigned i = 0; i < p->n; i++)
      mc7_pvk_out(fd, "%s=%s%s\n", p->e[i].key,
                  strcmp(p->e[i].key, "DM_VK_PCACHE") ? p->e[i].value : "(own file)",
                  p->e[i].changed ? "" : " (kept)");
   mc7_pvk_out(fd, "mesa log: %s\n", mesa_file ? mesa_name : "not changed");
   close(fd);
}

__attribute__((constructor)) static void
panvk_mc7_policy_init(void)
{
   const char *off = getenv("MC7_PANVK_POLICY");
   if (off && !strcmp(off, "0"))
      return;
   int sdk = 0;
#ifdef __ANDROID__
   sdk = android_get_device_api_level();
#endif
   struct mc7_pvk_policy p;
   mc7_pvk_apply_with(&p, mc7_pvk_meminfo_mib("MemAvailable"), mc7_pvk_meminfo_mib("MemTotal"),
                      sdk);
   if (p.peanuts)
      mc7_pvk_write_log(&p);
}
