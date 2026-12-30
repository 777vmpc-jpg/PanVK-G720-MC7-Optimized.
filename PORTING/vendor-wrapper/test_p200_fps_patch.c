/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_p200_fps_patch.h"

static char dir[256];
static const char B731[] = "731ae9feaa0c8856657f5123951cf2d2";
static const char PN731[] = "731AE9FEAA0C8856657F5123951CF2D200000000000000000000000000000000";

static void make_pack(const char *build, uint64_t text_end, uint64_t off, uint32_t w0, uint32_t w1) {
    char p[512];
    snprintf(p, sizeof p, "%s/main.fixups.tsv", dir);
    FILE *f = fopen(p, "w");
    assert(f);
    fprintf(f, "# PATCH_OFF 10000000\n# IMAGE_SIZE 10000000\n# TEXT_END %llx\n# BUILD_ID %s\n",
            (unsigned long long)text_end, build);
    fclose(f);
    snprintf(p, sizeof p, "%s/main.patched.bin", dir);
    int fd = open(p, O_CREAT | O_TRUNC | O_WRONLY | O_CLOEXEC, 0600);
    assert(fd >= 0);
    assert(!ftruncate(fd, (off_t)(off + 64u)));
    uint32_t pair[2] = {w0, w1};
    assert(pwrite(fd, pair, sizeof pair, (off_t)off) == (ssize_t)sizeof pair);
    close(fd);
}

static void clean_env(void) {
    unsetenv("DM_TEMP");
    unsetenv("DM_OPTION_PATCHES");
    unsetenv("MC7_FC_30_PATCH");
    unsetenv("DM_FPS_TARGET");
    unsetenv("DM_FPS_LIMIT");
    unsetenv("DM_FPS_LOCK_ROWS");
    unsetenv("DM_PATCH_VARIANT");
    setenv("PN_BUILD_ID", PN731, 1);
    setenv("MC7_FC_PACK", dir, 1);
}

int main(void) {
    char tmpl[] = "/tmp/mc7-p200-XXXXXX";
    char *d = mkdtemp(tmpl);
    assert(d);
    snprintf(dir, sizeof dir, "%s", d);

    make_pack(B731, 0xa000000ULL, 0x5d784c8ULL, MC7_P200_FMOV_30, MC7_P200_STUR_Q1);
    struct mc7_p200_report rep;
    clean_env();
    assert(mc7_p200_prepare(&rep) == 1);
    assert(rep.stur_off == 0x5d784ccULL && !strcmp(rep.build, B731));
    assert(!strcmp(getenv("DM_OPTION_PATCHES"), "731ae9feaa0c8856657f5123951cf2d2,m0x5d784cc,2181803c,1f2003d5"));

    /* Existing DM_OPTION_PATCHES kept */
    assert(mc7_p200_prepare(&rep) == 2);

    /* Explicit 30 fps cap respected */
    clean_env();
    setenv("DM_FPS_TARGET", "30", 1);
    assert(mc7_p200_prepare(&rep) == 0 && !getenv("DM_OPTION_PATCHES"));

    /* Explicit MC7_FC_30_PATCH=0 respected */
    clean_env();
    setenv("MC7_FC_30_PATCH", "0", 1);
    assert(mc7_p200_prepare(&rep) == 0 && !getenv("DM_OPTION_PATCHES"));

    /* Late call (DM_TEMP already set) does not set DM_OPTION_PATCHES */
    clean_env();
    setenv("DM_TEMP", "/t/0100C49025D3E000", 1);
    assert(mc7_p200_prepare(&rep) == -1 && !getenv("DM_OPTION_PATCHES"));

    /* Mismatched instruction word rejected safely */
    make_pack(B731, 0xa000000ULL, 0x5d784c8ULL, MC7_P200_FMOV_30, 0xd503201fu);
    clean_env();
    assert(mc7_p200_prepare(&rep) == -6 && !getenv("DM_OPTION_PATCHES"));

    char p[512];
    snprintf(p, sizeof p, "%s/main.fixups.tsv", dir); unlink(p);
    snprintf(p, sizeof p, "%s/main.patched.bin", dir); unlink(p);
    rmdir(dir);
    puts("P200 FC 27 30fps regulator patch PASS");
    return 0;
}
