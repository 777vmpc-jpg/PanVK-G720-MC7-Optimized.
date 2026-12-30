/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P200 (118.40.250): pre-seal binary patch via Peanuts's DM_OPTION_PATCHES that stops Frostbite's
 * GameRenderSettings.Enable setter in EA SPORTS FC 27 from resetting the FIFA frame regulator back
 * to 30.0 fps on scene / cutscene / replay transitions.
 *
 * In main 731ae9feaa0c8856657f5123951cf2d2 (update 655360, main+0x5d784c8) and
 * 464512b32a94dd3b6517a5b5d711d0d0 (update 524288, main+0x5d75db8), the regulator constructor
 * initializes [+0x8] and [+0x10] to 60.0, and the Switch setter overwrites both with 30.0:
 *   fmov v1.2d, #30.0      (0x6f01f7c1, LE bytes c1f7016f)
 *   stur q1, [x9, #8]      (0x3c808121, LE bytes 2181803c)
 * We read main.patched.bin on disk at bridge_open() readiness (before DM_TEMP is set) to verify
 * both 32-bit words and text_end bounds before exporting DM_OPTION_PATCHES to NOP the stur
 * (0xd503201f, LE bytes 1f2003d5). MC7_FC_30_PATCH=0 disables it. */
#pragma once
#include "mc7_fc_camera_scan.h"

#define MC7_P200_FMOV_30  0x6f01f7c1u
#define MC7_P200_STUR_Q1  0x3c808121u

struct mc7_p200_report {
    char build[33];
    uint64_t stur_off;
};

/* Return codes:
 *  1: verified on disk and DM_OPTION_PATCHES set
 *  0: off, not FC 27, or 30 fps target explicitly requested
 *  2: existing DM_OPTION_PATCHES preserved
 * -1: too late (DM_TEMP already set; modules may be loaded)
 * -4: pack dir / fixups not found
 * -5: build mismatch or unknown FC build
 * -6: expected instruction words at offset did not match
 * -8: main.patched.bin unreadable */
static inline int mc7_p200_prepare(struct mc7_p200_report *rep) {
    if (rep) memset(rep, 0, sizeof *rep);
    const char *sw = getenv("MC7_FC_30_PATCH");
    if (sw && !strcmp(sw, "0")) return 0;
    const char *ft = getenv("DM_FPS_TARGET"), *fl = getenv("DM_FPS_LIMIT");
    if ((ft && atoi(ft) > 0 && atoi(ft) <= 30) || (fl && atoi(fl) > 0 && atoi(fl) <= 30)) return 0;
    const char *t = getenv("DM_TEMP");
    if (t && *t) return -1;
    const char *existing = getenv("DM_OPTION_PATCHES");
    if (existing && *existing) return 2;
    const char *hint = mc7_fcs_build_hint();
    if (!hint) return 0;

    uint64_t fmov_off = 0;
    if (!strncasecmp(hint, MC7_FC_BUILD_655360, 32)) fmov_off = 0x5d784c8ULL;
    else if (!strncasecmp(hint, MC7_FC_CAMERA_BUILD, 32)) fmov_off = 0x5d75db8ULL;
    else return 0;

    char dir[384], path[512], build[33] = {0};
    uint64_t text_end = 0;
    if (mc7_fcs_pack_dir(dir, sizeof dir)) return -4;
    int n = snprintf(path, sizeof path, "%s/main.fixups.tsv", dir);
    if (n <= 0 || (size_t)n >= sizeof path) return -4;
    if (mc7_fcs_fixups(path, build, &text_end)) return -8;
    if (strncasecmp(hint, build, 32)) return -5;
    if (strspn(build, "0123456789abcdef") != 32 || fmov_off + 8u > text_end) return -5;

    n = snprintf(path, sizeof path, "%s/main.patched.bin", dir);
    if (n <= 0 || (size_t)n >= sizeof path) return -8;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -8;
    struct stat st;
    uint32_t w[2] = {0, 0};
    int rd_err = fstat(fd, &st) || (uint64_t)st.st_size < fmov_off + 8u ||
                 mc7_fcs_read_full(fd, w, sizeof w, fmov_off);
    close(fd);
    if (rd_err) return -8;
    if (w[0] != MC7_P200_FMOV_30 || w[1] != MC7_P200_STUR_Q1) return -6;

    const uint64_t stur_off = fmov_off + 4u;
    char spec[128];
    n = snprintf(spec, sizeof spec, "%s,m0x%llx,2181803c,1f2003d5",
                 build, (unsigned long long)stur_off);
    if (n <= 0 || (size_t)n >= sizeof spec || setenv("DM_OPTION_PATCHES", spec, 1)) return -8;
    if (rep) {
        memcpy(rep->build, build, sizeof rep->build);
        rep->stur_off = stur_off;
    }
    return 1;
}
