/* SPDX-License-Identifier: GPL-3.0-or-later
 * P170 (118.40.230): which shaders and pipelines are the depth of field's, what is left out and when, and the table a second thread reads. With files: what each module is. */
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_p170_dof.h"
static uint32_t *rd(const char *f, size_t *n) { FILE *h = fopen(f, "rb"); assert(h); assert(!fseek(h, 0, SEEK_END)); const long b = ftell(h); rewind(h); uint32_t *w = malloc((size_t)b); assert(w && fread(w, 1, (size_t)b, h) == (size_t)b); fclose(h); *n = (size_t)b / 4; return w; }
static p170_set set;
static atomic_bool stop;
static void *reader(void *x) { (void)x; while (!atomic_load(&stop)) for (uint64_t i = 1; i < 700; i++) { const int k = p170_kind(&set, 0xb400007000000000ull + i * 0x90); if (k != 0 && k != 1 + (int)(i % 3)) return (void *)1; } return NULL; }
int main(int c, char **v) {
    if (c > 1) {   /* <kind> <module> ... */
        for (int i = 1; i + 1 < c; i += 2) { size_t n = 0; uint32_t *w = rd(v[i + 1], &n); const int k = p170_module(w, n); if (k != atoi(v[i])) { printf("FAIL %s is %d, not %s\n", v[i + 1], k, v[i]); return 1; }
            for (size_t cut = 0; cut < n; cut += 7) { uint32_t *q = malloc((cut + !cut) * 4); assert(q); memcpy(q, w, cut * 4); (void)p170_module(q, cut); free(q); }   /* never past the end */
            w[4 + n / 2] = 0; (void)p170_module(w, n); free(w); }
        printf("P170 modules PASS (%d)\n", (c - 1) / 2); return 0;
    }
    /* the pipelines: only the last draw may blend, and only so that the picture under it stays */
    VkPipelineColorBlendAttachmentState x = { .blendEnable = VK_TRUE, .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA, .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, .colorWriteMask = 15 };
    VkPipelineColorBlendStateCreateInfo b = { .attachmentCount = 1, .pAttachments = &x };
    assert(p170_pipeline(P170_BLEND, &b) == P170_BLEND && !p170_pipeline(P170_BLUR, &b) && !p170_pipeline(P170_COPY, &b) && !p170_pipeline(P170_NONE, &b) && !p170_pipeline(P170_BLEND, NULL));
    x.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO; assert(!p170_pipeline(P170_BLEND, &b));
    x.srcColorBlendFactor = VK_BLEND_FACTOR_ONE; x.dstColorBlendFactor = VK_BLEND_FACTOR_ONE; assert(!p170_pipeline(P170_BLEND, &b));
    x.srcColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; x.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; assert(p170_pipeline(P170_BLEND, &b));
    x.colorBlendOp = VK_BLEND_OP_MAX; assert(!p170_pipeline(P170_BLEND, &b));
    x.colorBlendOp = VK_BLEND_OP_ADD; x.blendEnable = VK_FALSE; assert(!p170_pipeline(P170_BLEND, &b) && p170_pipeline(P170_BLUR, &b) == P170_BLUR && p170_pipeline(P170_COPY, &b) == P170_COPY);
    b.attachmentCount = 2; assert(!p170_pipeline(P170_COPY, &b)); b.attachmentCount = 1; b.logicOpEnable = VK_TRUE; assert(!p170_pipeline(P170_COPY, &b));
    /* what is left out */
    p170_state s; memset(&s, 0, sizeof s);
    assert(!p170_skip(&s, P170_COPY, 960, 540, 1000) && !p170_skip(&s, P170_BLUR, 960, 540, 1000));      /* the first scene picture: the blur is made, nobody shows it */
    assert(p170_skip(&s, P170_BLEND, 1920, 1080, 1001) && !p170_skip(&s, P170_NONE, 1920, 1080, 1001) && !p170_skip(&s, P170_BLEND, 0, 0, 1001));
    assert(p170_skip(&s, P170_COPY, 960, 540, 1030) && p170_skip(&s, P170_BLUR, 960, 540, 1030));
    assert(!p170_skip(&s, P170_COPY, 1920, 1080, 1030) && !p170_skip(&s, P170_COPY, 320, 180, 1030) && !p170_skip(&s, P170_COPY, 960, 539, 1030));   /* the game's other copies */
    assert(p170_skip(&s, P170_COPY, 960, 540, 1001 + P170_RECENT) && !p170_skip(&s, P170_COPY, 960, 540, 1002 + P170_RECENT) && !p170_skip(&s, P170_BLUR, 960, 540, 900));   /* play, or a clock read before */
    assert(p170_skip(&s, P170_BLEND, 1280, 720, 5000) && p170_skip(&s, P170_BLUR, 640, 360, 5010) && !p170_skip(&s, P170_BLUR, 960, 540, 5010));
    assert(atomic_load(&s.blends) == 2 && atomic_load(&s.others) == 4);
    /* the table: one writer, one reader; a destroyed pipeline's handle comes again as something else; full: drawn */
    assert(!p170_kind(&set, 5));
    pthread_t t; assert(!pthread_create(&t, NULL, reader, NULL));
    for (int r = 0; r < 300; r++) for (uint64_t i = 1; i < 700; i++) p170_put(&set, 0xb400007000000000ull + i * 0x90, (r + (int)i) % 5 ? 1 + (int)(i % 3) : 0);
    atomic_store(&stop, true); void *bad = NULL; assert(!pthread_join(t, &bad) && !bad);
    for (uint64_t i = 1; i < 700; i++) assert(p170_kind(&set, 0xb400007000000000ull + i * 0x90) == ((299 + (int)i) % 5 ? 1 + (int)(i % 3) : 0));
    for (uint64_t i = 5000; i < 7000; i++) p170_put(&set, i * 0x1000, 1);
    assert(atomic_load(&set.used) == P170_N * 3 / 4 && !p170_kind(&set, 6999ull * 0x1000) && p170_kind(&set, 0xb400007000000000ull + 0x90 * 2) == 3);
    puts("P170 PASS"); return 0;
}
