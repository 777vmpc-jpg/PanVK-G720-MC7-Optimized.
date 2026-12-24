/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P137 (118.40.205): who holds the process's memory, once a run, in the match or the fight.
 *
 * The process takes 2.3 to 2.6 GB in FC 27 and the driver knows its own part only (images, pools, scratch). The kernel lists every mapping with what of it is in
 * memory and what went to swap; this adds them up by name and logs the largest. It runs on the log's thread and changes nothing. MC7_RAM_LOG=0 off. */
#pragma once
#include <ctype.h>
#include "mc7_p113_cores.h"

enum { P137_NAMES = 192, P137_TOP = 16 };
struct p137_n { char name[48]; uint64_t kb, swap; unsigned maps; };
/* The name a mapping counts under: its file's last part or its tag, numbers left out so that alike ones come together. */
static void p137_name(const char *path, char *out, size_t cap) {
    const char *s = path; size_t n = 0;
    if (*s == '/') { const char *l = strrchr(s, '/'); if (l && l[1]) s = l + 1; }
    for (; *s && n + 1 < cap; s++) { if (isdigit((unsigned char)*s)) { if (n && out[n - 1] == '#') continue; out[n++] = '#'; } else out[n++] = *s; }
    out[n] = 0; if (!n) snprintf(out, cap, "(no name)");
}
static bool p137_head(char *l, char **path) {   /* "7f00-7f01 rw-p 00000000 00:00 0    name" */
    unsigned long long a, b; int at = 0;
    if (sscanf(l, "%llx-%llx %*4s %*x %*s %*u%n", &a, &b, &at) != 2 || !at) return false;
    char *p = l + at; while (*p == ' ') p++;
    p[strcspn(p, "\r\n")] = 0; *path = p; return true;
}
static int p137_cmp(const void *x, const void *y) { const struct p137_n *a = x, *b = y; const uint64_t i = a->kb + a->swap, j = b->kb + b->swap; return i < j ? 1 : i > j ? -1 : 0; }
static bool p137_read(FILE *f, char *out, size_t cap) {
    struct p137_n *t = calloc(P137_NAMES, sizeof *t); if (!t) return false;
    unsigned n = 0, cur = 0; uint64_t kb = 0, swap = 0, v; unsigned maps = 0; char l[512], *path;
    while (fgets(l, sizeof l, f)) {
        if (p137_head(l, &path)) {
            char name[48]; p137_name(path, name, sizeof name); maps++;
            for (cur = 0; cur < n && strcmp(t[cur].name, name); cur++) {}
            if (cur == n) { if (n < P137_NAMES - 1) { snprintf(t[n++].name, sizeof t->name, "%s", name); } else { cur = P137_NAMES - 1; snprintf(t[cur].name, sizeof t->name, "others"); } }
            t[cur].maps++;
        } else if (maps && sscanf(l, "Pss: %llu", (unsigned long long *)&v) == 1) { t[cur].kb += v; kb += v; }
        else if (maps && sscanf(l, "SwapPss: %llu", (unsigned long long *)&v) == 1) { t[cur].swap += v; swap += v; }
    }
    if (!maps) { free(t); return false; }
    qsort(t, P137_NAMES, sizeof *t, p137_cmp);
    size_t o = (size_t)snprintf(out, cap, "P137 memory of the process: %llu MB in memory, %llu MB in swap, %u mappings; largest (MB in memory + in swap, mappings):", (unsigned long long)kb / 1024,
        (unsigned long long)swap / 1024, maps);
    for (unsigned i = 0; i < P137_TOP && t[i].maps && o < cap; i++) o += (size_t)snprintf(out + o, cap - o, "%s %s %llu+%llu (%u)", i ? "," : "", t[i].name,
        (unsigned long long)t[i].kb / 1024, (unsigned long long)t[i].swap / 1024, t[i].maps);
    free(t); return true;
}
/* Every 5 s. After a minute of a match or a fight, once. */
static void p137_tick(bool busy) {
    static unsigned n; static bool done; const char *e;
    if (done || !busy || ++n < 12) return;
    done = true; e = getenv("MC7_RAM_LOG"); if (e && !strcmp(e, "0")) return;
    char s[960]; const uint64_t t0 = p113_now(); FILE *f = fopen("/proc/self/smaps", "re");
    if (f && p137_read(f, s, sizeof s)) { const size_t o = strlen(s); snprintf(s + o, sizeof s - o, "; read in %llu ms", (unsigned long long)(p113_now() - t0)); if (p113_say) p113_say(s); }
    if (f) fclose(f);
}
