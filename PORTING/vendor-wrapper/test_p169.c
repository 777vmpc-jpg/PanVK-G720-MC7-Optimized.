/* SPDX-License-Identifier: GPL-3.0-or-later
 * P169: a small Frostbite module in memory (names, records, the constructor's and the readers' code) and the real search over this process's own mappings. */
#include <assert.h>
#include <sys/mman.h>
#include "mc7_p169_detail.h"

static uint8_t *base; enum { TEXT = 0x300000, RO = TEXT, DATA = 0x400000, SIZE = 0x700000 };
static uint32_t names = RO + 0x40;
static uint64_t name(const char *s) { const uint32_t at = names; strcpy((char *)base + at, s); names += (uint32_t)strlen(s) + 1; return (uint64_t)(uintptr_t)base + at; }
static void pair(uint32_t i, int r, uint64_t target) {
    uint32_t *t = (uint32_t *)(void *)base; const int64_t imm = (int64_t)((target & ~0xfffull) - ((i * 4ull) & ~0xfffull)) / 4096;
    t[i] = 0x90000000u | (uint32_t)(imm & 3) << 29 | (uint32_t)(imm >> 2 & 0x7ffff) << 5 | (uint32_t)r; t[i + 1] = 0x91000000u | (uint32_t)(target & 0xfff) << 10 | (uint32_t)r << 5 | (uint32_t)r;
}
static void field(uint32_t at, const char *n, uint32_t off, uint64_t type) { uint64_t *w = (uint64_t *)(void *)(base + at); w[0] = name(n); w[1] = 7; w[2] = off; w[3] = type; }
static void class(uint32_t rec, const char *n, uint32_t list, uint32_t ti, uint32_t cache, uint32_t code, const uint8_t *object) {
    const uint64_t b = (uint64_t)(uintptr_t)base; *(uint64_t *)(void *)(base + rec) = name(n); *(uint64_t *)(void *)(base + rec + 0x40) = b + list;
    pair(code, 19, ti); pair(code + 2, 8, rec); ((uint32_t *)(void *)base)[code + 4] = 0xF9000000u | 19 << 5 | 8;
    pair(code + 40, 1, ti); pair(code + 42, 2, cache);
    *(uint64_t *)(void *)(base + cache) = (uint64_t)(uintptr_t)object; if (object) *(uint64_t *)(void *)(uintptr_t)(object + 8) = b + ti;
}
int main(void) {
    assert(p169_percent(NULL) == 70 && p169_percent("50") == 50 && p169_percent("100") == 100 && p169_percent("7") == 70 && p169_percent("x") == 70);
    static p169_engine e; const char *why;
    assert(!p169_find(&e, &why));   /* nothing of the kind in this process, and its own copy of the names is no module */
    base = mmap(NULL, SIZE + (1ull << 31), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);   /* 2 GB of the game's heap right after it */ assert(base != MAP_FAILED);
    static uint8_t sim[0x100], mesh[0x100], world[0x100]; const uint64_t F = (uint64_t)(uintptr_t)base + 0x500000, I = F + 0x100;
    const uint32_t edge = 0x100000 / 4 - 3;   /* the constructor's code across the border of two pieces */
    class(DATA + 0x100, "SimulationTimeSettings", DATA + 0x1000, 0x600000, 0x601000, 1000, sim);
    field(DATA + 0x1000, "MaxSimFps", 0x34, F); field(DATA + 0x1020, "ForceSimRate", 0x38, I);
    class(0x500000 - 0x20, "MeshSettings", DATA + 0x2000, 0x600040, 0x601008, edge, NULL);   /* the record across a border too */
    field(DATA + 0x2000, "ForceLod", 0x20, I); field(DATA + 0x2020, "GlobalLodScale", 0x24, F); field(DATA + 0x2040, "LoadingEnabled", 0x28, I);
    class(DATA + 0x300, "WorldRenderSettings", DATA + 0x3000, 0x600080, 0x601010, 9000, world);
    field(DATA + 0x3000, "ShadowmapResolution", 0x20, I); field(DATA + 0x3020, "Other", 0x24, I);
    class(DATA + 0x500, "PlainSettings", DATA + 0x4000, 0x6000c0, 0x601018, 12000, NULL); field(DATA + 0x4000, "Nothing", 0x20, I);
    assert(!mprotect(base, TEXT, PROT_READ | PROT_EXEC) && !mprotect(base + 0x3f0000, 4096, PROT_NONE) && !mprotect(base + 0x450000, 4096, PROT_READ));   /* as a host's own protections leave it */
    const bool ok = p169_find(&e, &why); printf("%s: %d classes, mesh %d, offset %#x\n", why, e.nc, e.mesh, e.lod_off);
    assert(ok && e.nc == 2 && e.lod_off == 0x24 && e.c[e.mesh].ncache == 1 && e.lo == (uint64_t)(uintptr_t)base);
    float own = 0, put = 0, v;
    assert(p169_apply(&e, 70, &own, &put) == -1);   /* not made yet */
    *(uint64_t *)(void *)(base + 0x601008) = (uint64_t)(uintptr_t)mesh; assert(p169_apply(&e, 70, &own, &put) == -1);   /* something else in the word */
    *(uint64_t *)(void *)(mesh + 8) = (uint64_t)(uintptr_t)base + 0x600040; *(float *)(void *)(mesh + 0x24) = 0; assert(p169_apply(&e, 70, &own, &put) == -2);
    *(float *)(void *)(mesh + 0x24) = 2; assert(p169_apply(&e, 70, &own, &put) == 1 && own == 2); memcpy(&v, mesh + 0x24, 4); assert(fabsf(v - 1.4f) < 1e-6f);
    assert(p169_apply(&e, 70, &own, &put) == 0); memcpy(&v, mesh + 0x24, 4); assert(fabsf(v - 1.4f) < 1e-6f);   /* never twice */
    *(float *)(void *)(mesh + 0x24) = 1; assert(p169_apply(&e, 70, &own, &put) == 1 && put == 0.7f);   /* the game set it anew */
    char s[900]; *(int32_t *)(void *)(world + 0x20) = 2048; for (int c = 0; c < e.nc; c++) { p169_line(&e, &e.c[c], s, sizeof s); puts(s); if (c != e.mesh) assert(!strcmp(s, "WorldRenderSettings: ShadowmapResolution=2048")); }
    assert(!p169_rd(8, &v, 4) && !p169_wr(8, &v, 4));   /* a page that is not there is an error */
    /* another type: left alone */
    ((uint64_t *)(void *)(base + DATA + 0x2020))[3] = I; assert(!p169_find(&e, &why)); printf("%s\n", why); assert(!strcmp(why, "GlobalLodScale is no float"));
    puts("P169: found by name, checked, written once"); return 0;
}
