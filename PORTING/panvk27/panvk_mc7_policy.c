/* SPDX-License-Identifier: MIT
 *
 * MC7 PanVK27 G720: applies the Peanuts Native host profile of MC7 b23 (see
 * mc7_panvk_policy.h) and writes one short text file next to the b23 driver's logs
 * (Download, then Download/MC7-Logs, then the title's temp directory) with what was set.
 *
 * When: Peanuts Native loads the driver for a readiness check before it sets the title's paths
 * (DM_TEMP), and a library is loaded once, so the profile is applied at the first
 * vkCreateInstance or vkCreateDevice that sees an absolute DM_TEMP (b24 tried at load only and
 * missed the game). For a Peanuts process, Mesa's own log (warnings and errors, GPU faults
 * among them) goes to a file there from the first load on, unless MESA_LOG_FILE is given.
 *
 * The files hold switch names and values, the host revision, the title name and GPU facts:
 * no paths, game data or personal data.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifdef __ANDROID__
#include <android/api-level.h>
#endif

#define MC7_PVK_HOST_DRAW_DEFAULTS 1
#include "mc7_panvk_policy.h"
#include "panvk_mc7_policy.h"

#define MC7_PVK_NAME "MC7 PanVK27 G720 b31"

static pthread_mutex_t mc7_pvk_lock = PTHREAD_MUTEX_INITIALIZER;
static bool mc7_pvk_applied;
/* "<app>_<date>_<pid>", fixed at load so the profile and Mesa logs pair up. */
static char mc7_pvk_stamp[192];
/* The MC7 log, once written. */
static char mc7_pvk_log_path[1200];
static char mc7_pvk_mesa_name[256];

static const char *const mc7_pvk_dirs[] = {
   "/storage/emulated/0/Download",
   "/storage/emulated/0/Download/MC7-Logs",
};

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

static bool
mc7_pvk_disabled(void)
{
   const char *off = getenv("MC7_PANVK_POLICY");
   return off && !strcmp(off, "0");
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

/* A new file in the first log directory that takes one; its directory in *dir_out. */
static int
mc7_pvk_create(const char *name, const char **dir_out)
{
   for (unsigned i = 0; i < sizeof(mc7_pvk_dirs) / sizeof(mc7_pvk_dirs[0]); i++) {
      if (i == 1)
         (void)mkdir(mc7_pvk_dirs[i], 0755);
      int fd = mc7_pvk_open_in(mc7_pvk_dirs[i], name);
      if (fd >= 0) {
         *dir_out = mc7_pvk_dirs[i];
         return fd;
      }
   }
   const char *temp = getenv("DM_TEMP");
   if (temp && temp[0] == '/' && strlen(temp) < 900) {
      int fd = mc7_pvk_open_in(temp, name);
      if (fd >= 0) {
         *dir_out = temp;
         return fd;
      }
   }
   return -1;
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

/* Mesa's log to a file beside the MC7 log, unless the user chose a log already. Mesa opens it
 * at its first message, once per process, so this has to happen before that. */
static void
mc7_pvk_mesa_log(void)
{
   if (mc7_pvk_mesa_name[0] || getenv("MESA_LOG_FILE") || getenv("MESA_LOG_FILE_AUTO") ||
       getenv("MESA_LOG"))
      return;
   char name[256];
   snprintf(name, sizeof(name), "mc7_panvk_mesa_%s.txt", mc7_pvk_stamp);
   const char *dir = NULL;
   int fd = mc7_pvk_create(name, &dir);
   if (fd < 0)
      return;
   close(fd);
   char path[1200];
   int n = snprintf(path, sizeof(path), "%s/%s", dir, name);
   if (n <= 0 || (size_t)n >= sizeof(path))
      return;
   setenv("MESA_LOG_FILE", path, 0);
   setenv("MESA_LOG_LEVEL", "info", 0);
   snprintf(mc7_pvk_mesa_name, sizeof(mc7_pvk_mesa_name), "%s", name);
}

static void
mc7_pvk_write_log(const struct mc7_pvk_policy *p, const char *when)
{
   char name[256];
   snprintf(name, sizeof(name), "mc7_panvk_%s.txt", mc7_pvk_stamp);
   const char *dir = NULL;
   int fd = mc7_pvk_create(name, &dir);
   if (fd < 0)
      return;
   int n = snprintf(mc7_pvk_log_path, sizeof(mc7_pvk_log_path), "%s/%s", dir, name);
   if (n <= 0 || (size_t)n >= sizeof(mc7_pvk_log_path))
      mc7_pvk_log_path[0] = '\0';

   const char *build = getenv("DM_BUILD_COMMIT");
   char rev[16];
   snprintf(rev, sizeof(rev), "%.12s", build && *build ? build : "unset");
   mc7_pvk_out(fd, MC7_PVK_NAME " | Mesa 27.0.0-devel PanVK (SyaVK v0.0.2 187d67e, wonderkast02 PR 14 fixes, BC3 on ASTC, narrow BC barriers)\n");
   mc7_pvk_out(fd, "run=%s applied=%s\n", mc7_pvk_stamp, when);
   mc7_pvk_out(fd, "host=%s native022=%d native021=%d title=%s sdk=%d avail_mib=%u total_mib=%u\n",
               rev, p->host022, p->host021, mc7_pvk_title_name(p), p->sdk, p->avail_mib,
               p->total_mib);
   for (unsigned i = 0; i < p->n; i++)
      mc7_pvk_out(fd, "%s=%s%s\n", p->e[i].key,
                  strcmp(p->e[i].key, "DM_VK_PCACHE") ? p->e[i].value : "(own file)",
                  p->e[i].changed ? "" : " (kept)");
   mc7_pvk_out(fd, "mesa log: %s\n", mc7_pvk_mesa_name[0] ? mc7_pvk_mesa_name : "not changed");
   close(fd);
   /* Use PanVK's existing periodic image reports. The second plane
    * of emulated BC images is already part of VkMemoryRequirements. */
   if (mc7_pvk_log_path[0] && p->fc && p->host022)
      setenv("PANVK_IMAGE_STATS_FILE", mc7_pvk_log_path, 0);
}

static void
mc7_pvk_run(const char *when)
{
   if (mc7_pvk_disabled())
      return;
   pthread_mutex_lock(&mc7_pvk_lock);
   if (!mc7_pvk_applied) {
      int sdk = 0;
#ifdef __ANDROID__
      sdk = android_get_device_api_level();
#endif
      struct mc7_pvk_policy p;
      mc7_pvk_apply_with(&p, mc7_pvk_meminfo_mib("MemAvailable"),
                         mc7_pvk_meminfo_mib("MemTotal"), sdk);
      if (p.peanuts) {
         mc7_pvk_applied = true;
         mc7_pvk_mesa_log();
         mc7_pvk_write_log(&p, when);
      }
   }
   pthread_mutex_unlock(&mc7_pvk_lock);
}

void
panvk_mc7_policy_late(const char *when)
{
   mc7_pvk_run(when);
}

void
panvk_mc7_policy_note(const char *line)
{
   pthread_mutex_lock(&mc7_pvk_lock);
   if (mc7_pvk_log_path[0]) {
      int fd = open(mc7_pvk_log_path, O_WRONLY | O_APPEND | O_CLOEXEC | O_NOFOLLOW);
      if (fd >= 0) {
         mc7_pvk_out(fd, "%s\n", line);
         close(fd);
      }
   }
   pthread_mutex_unlock(&mc7_pvk_lock);
}

__attribute__((constructor)) static void
panvk_mc7_policy_init(void)
{
   if (mc7_pvk_disabled())
      return;
   char app[128] = {0}, date[32] = {0};
   time_t now = time(NULL);
   struct tm tm;
   memset(&tm, 0, sizeof(tm));
   localtime_r(&now, &tm);
   strftime(date, sizeof(date), "%Y%m%d-%H%M%S", &tm);
   mc7_pvk_app(app, sizeof(app));
   snprintf(mc7_pvk_stamp, sizeof(mc7_pvk_stamp), "%s_%s_%ld", app, date, (long)getpid());

   /* Peanuts Native and its forks: Mesa's log from the first load on (the readiness check
    * included), before Mesa writes its first message. */
   if (strstr(app, "nxnative") || strstr(app, "peanut"))
      mc7_pvk_mesa_log();

   mc7_pvk_run("load");
}
