/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* P169 (118.40.229): how fine the meshes of FC 27 are, asked of the game's own engine.
 *
 * Frostbite keeps its settings in objects it describes itself: a class record (its name; at +0x40 its field list) and per field a record of 0x20 bytes (name, hash, offset
 * at +0x10, type at +0x18). Peanuts already uses this for the simulation rate (engine/host/hle_fpslock.c of igawa6/peanuts-native, GPL-3.0; the layout and the way from the
 * record to the live object are from there). MeshSettings' GlobalLodScale says how soon a mesh gives way to its coarser one. Nothing here is a fixed address: names are looked
 * for, so an update of the game does not matter, and whatever does not fit is left alone.
 *
 * Before a value is written: the class was found by its name, the field by its name, its type is the very type of SimulationTimeSettings' MaxSimFps (a float), the object
 * says it is of that class, and the value is a sensible one. Reads and writes go through process_vm_readv / writev on this process: a page that went away is an error, not a crash.
 *
 * The work: one look through the game's code on a thread of its own while the game loads, then one read a second. */
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

#define P169_DEFAULT 70u
enum { P169_CLASSES = 40, P169_CACHES = 8, P169_FIELDS = 600, P169_RUNS = 24, P169_SEGS = 256 };
#define P169_GAP (1ull << 20)      /* a protected page or two inside the module */
#define P169_DATA (256ull << 20)   /* a module's data follows its code: this far after the last code at most */
typedef struct { uint64_t a, b; bool x; } p169_seg;
typedef struct { uint64_t rec, name, list, ti, cache[P169_CACHES]; int ncache; } p169_class;
typedef struct {
    uint64_t lo, hi; p169_seg seg[P169_SEGS]; int nseg;        /* the module's run of mappings */
    uint64_t float_type; p169_class c[P169_CLASSES]; int nc, mesh; uint32_t lod_off; uint64_t lod_type;
} p169_engine;

static uint32_t p169_percent(const char *e) { char *end; if (!e || !*e) return P169_DEFAULT; unsigned long v = strtoul(e, &end, 10); return *end || v < 30 || v > 100 ? P169_DEFAULT : (uint32_t)v; }

static bool p169_rd(uint64_t at, void *to, size_t n) { struct iovec l = {to, n}, r = {(void *)(uintptr_t)at, n}; return process_vm_readv(getpid(), &l, 1, &r, 1, 0) == (ssize_t)n; }
static bool p169_wr(uint64_t at, const void *from, size_t n) { struct iovec l = {(void *)(uintptr_t)from, n}, r = {(void *)(uintptr_t)at, n}; return process_vm_writev(getpid(), &l, 1, &r, 1, 0) == (ssize_t)n; }
static bool p169_in(const p169_engine *e, uint64_t p, uint64_t n) { for (int i = 0; i < e->nseg; i++) if (p >= e->seg[i].a && p < e->seg[i].b) return n <= e->seg[i].b - p; return false; }
/* a name of the engine's: letters, digits, _ and :, 2 to 95 of them, inside the module */
static bool p169_name(const p169_engine *e, uint64_t p, char out[96]) {
    if (!p169_in(e, p, 2)) return false;
    size_t n = 96; while (n > 1 && !p169_in(e, p, n)) n /= 2;
    if (!p169_rd(p, out, n)) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = out[i]; if (!c) return i >= 2;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == ':')) return false;
    }
    return false;
}
/* field i of a list: its name, offset and type; false where the list ends */
static bool p169_field(const p169_engine *e, uint64_t list, unsigned i, char name[96], uint32_t *off, uint64_t *type) {
    const uint64_t f = list + i * 0x20ull; uint64_t w[4]; if ((f & 7) || !p169_in(e, f, 0x20) || !p169_rd(f, w, sizeof w) || !p169_name(e, w[0], name)) return false;
    *off = (uint32_t)w[2]; *type = w[3]; return true;
}
/* the address adrp / add at t and t + 1 (which sit at pc) put in register r (any when r is negative, *got says which); 0: something else */
static uint64_t p169_pair(const uint32_t *t, uint64_t pc, int r, int *got) {
    const uint32_t w = t[0], x = t[1]; const int d = (int)(w & 31);
    if ((w & 0x9F000000u) != 0x90000000u || (r >= 0 && d != r) || (x & 0xFFC00000u) != 0x91000000u || (int)(x & 31) != d || (int)(x >> 5 & 31) != d) return 0;
    int64_t imm = (int64_t)((w >> 29 & 3) | (w >> 5 & 0x7FFFF) << 2); if (imm & 1 << 20) imm -= 1 << 21;
    if (got) *got = d;
    return (uint64_t)((int64_t)(pc & ~4095ull) + imm * 4096 + (int64_t)(x >> 10 & 0xFFF));
}
static bool p169_word(const char *s) {   /* the fields worth a line */
    static const char *const w[] = {"Lod", "LOD", "Shadow", "Cull", "Quality", "Cutscene", "Replay", "Tessell", "Detail"};
    for (unsigned i = 0; i < sizeof w / sizeof *w; i++) if (strstr(s, w[i])) return true;
    return false;
}

/* A copy of the module a piece at a time: P169_PIECE bytes with P169_MARGIN on either side, so that what crosses a border is seen whole */
enum { P169_PIECE = 1 << 20, P169_MARGIN = 256 };
typedef void (*p169_look)(p169_engine *e, const uint8_t *p, uint64_t at, size_t before, size_t n, size_t after, void *ctx);
static void p169_each(p169_engine *e, int code, uint8_t *buf, p169_look look, void *ctx) {
    for (int i = 0; i < e->nseg; i++) if (code < 0 || e->seg[i].x == (code != 0)) for (uint64_t o = e->seg[i].a; o < e->seg[i].b; o += P169_PIECE) {
        const size_t before = o == e->seg[i].a ? 0 : P169_MARGIN; const uint64_t left = e->seg[i].b - o; const size_t n = left < P169_PIECE ? (size_t)left : P169_PIECE;
        const size_t after = left - n < P169_MARGIN ? (size_t)(left - n) : P169_MARGIN;
        if (p169_rd(o - before, buf, before + n + after)) look(e, buf + before, o, before, n, after, ctx);
    }
}
/* names that end in "Settings", as addresses, in order */
typedef struct { uint64_t *at; size_t n, room; uint64_t anchor; } p169_names;
static void p169_look_names(p169_engine *e, const uint8_t *p, uint64_t at, size_t before, size_t n, size_t after, void *ctx) {
    (void)e; p169_names *N = ctx; const uint8_t *q = p, *end = p + n + after;
    while (q < end && (q = memmem(q, (size_t)(end - q), "Settings", 9))) {
        const uint8_t *s = q; q += 9; if (s >= p + n) return;   /* the next piece's */
        while (s > p - before && s[-1]) s--;
        if (s == p - before && before) continue;
        if (N->n == N->room) { uint64_t *m = realloc(N->at, (N->room ? 2 * N->room : 1024) * 8); if (!m) return; N->at = m; N->room = N->room ? 2 * N->room : 1024; }
        N->at[N->n++] = at + (uint64_t)(s - p); if (!strcmp((const char *)s, "SimulationTimeSettings")) N->anchor = at + (uint64_t)(s - p);
    }
}
static int p169_order(const void *a, const void *b) { const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
/* records of a class: a name, and at +0x40 a list of fields. Only classes with a field worth a line are kept, MeshSettings always */
static void p169_look_records(p169_engine *e, const uint8_t *p, uint64_t at, size_t before, size_t n, size_t after, void *ctx) {
    (void)before; const p169_names *N = ctx;
    for (size_t o = 0; o < n && o + 0x48 <= n + after; o += 8) {
        uint64_t w[9]; memcpy(w, p + o, 8); if (w[0] < N->at[0] || w[0] > N->at[N->n - 1] || !bsearch(w, N->at, N->n, 8, p169_order)) continue;
        memcpy(w, p + o, sizeof w); char s[96], f[96]; uint32_t off; uint64_t type;
        if (!p169_name(e, w[0], s) || !p169_field(e, w[8], 0, f, &off, &type)) continue;
        const bool mesh = !strcmp(s, "MeshSettings"); bool keep = mesh; if (mesh && e->mesh >= 0) continue;
        for (unsigned k = 0; k < P169_FIELDS && p169_field(e, w[8], k, f, &off, &type); k++) {
            if (w[0] == N->anchor && !strcmp(f, "MaxSimFps")) e->float_type = type;
            if (mesh && !strcmp(f, "GlobalLodScale")) { e->lod_off = off; e->lod_type = type; }
            keep |= p169_word(f);
        }
        if (!keep || (e->nc == P169_CLASSES && !mesh)) continue;
        const int c = e->nc < P169_CLASSES ? e->nc++ : P169_CLASSES - 1;
        e->c[c] = (p169_class){.rec = at + o, .name = w[0], .list = w[8]}; if (mesh) e->mesh = c;
    }
}
/* the constructor that registers a class: adrp / add of its type information, then adrp / add of the record and str of it there */
static void p169_look_types(p169_engine *e, const uint8_t *p, uint64_t at, size_t before, size_t n, size_t after, void *ctx) {
    (void)ctx; const uint32_t *t = (const uint32_t *)(const void *)p; const int64_t least = -(int64_t)(before / 4);
    for (int64_t k = 0; k < (int64_t)(n / 4) && (size_t)(k + 3) * 4 <= n + after; k++) {
        if ((t[k + 2] & 0xFFFFFC00u) != 0xF9000000u) continue;
        int r = -1; const uint64_t to = p169_pair(t + k, at + (uint64_t)k * 4, -1, &r); if (!to || (int)(t[k + 2] & 31) != r) continue;
        for (int c = 0; c < e->nc; c++) if (e->c[c].rec == to && !e->c[c].ti) {
            const int xt = (int)(t[k + 2] >> 5 & 31);
            for (int64_t j = k - 6 < least ? least : k - 6; j < k; j++) { const uint64_t ti = p169_pair(t + j, at + (uint64_t)(j * 4), xt, NULL); if (ti) e->c[c].ti = ti; }
        }
    }
}
/* whoever reads the settings: x1 the type information, x2 the word that keeps the object's address */
static void p169_look_readers(p169_engine *e, const uint8_t *p, uint64_t at, size_t before, size_t n, size_t after, void *ctx) {
    (void)ctx; const uint32_t *t = (const uint32_t *)(const void *)p; const int64_t least = -(int64_t)(before / 4), most = (int64_t)((n + after) / 4) - 1;
    for (int64_t k = 0; k < (int64_t)(n / 4) && k < most; k++) {
        if ((t[k] & 0x9F00001Fu) != 0x90000001u) continue;
        const uint64_t ti = p169_pair(t + k, at + (uint64_t)k * 4, 1, NULL); if (!ti) continue;
        for (int c = 0; c < e->nc; c++) if (e->c[c].ti == ti) for (int64_t j = k - 8 < least ? least : k - 8; j < k + 10 && j < most; j++) {
            const uint64_t w = p169_pair(t + j, at + (uint64_t)(j * 4), 2, NULL); if (!w || (w & 7) || !p169_in(e, w, 8)) continue;
            bool known = false; for (int q = 0; q < e->c[c].ncache; q++) known |= e->c[c].cache[q] == w;
            if (!known && e->c[c].ncache < P169_CACHES) e->c[c].cache[e->c[c].ncache++] = w;
            break;
        }
    }
}
/* The module among this process's mappings and its classes. *why says where it stopped */
static bool p169_find_in(p169_engine *e, const char **why) {
    uint8_t *buf = malloc(P169_PIECE + 2 * P169_MARGIN); p169_names N = {0}; e->nc = 0; e->mesh = -1; e->float_type = 0;
    *why = "no Frostbite here"; if (!buf) return false;
    p169_each(e, -1, buf, p169_look_names, &N);
    if (!N.anchor) { free(N.at); free(buf); return false; }
    qsort(N.at, N.n, 8, p169_order); p169_each(e, 0, buf, p169_look_records, &N); free(N.at);
    if (e->float_type && e->nc) { p169_each(e, 1, buf, p169_look_types, NULL); p169_each(e, 1, buf, p169_look_readers, NULL); }
    free(buf);
    *why = "its description of itself is another one"; if (!e->float_type) return false;
    *why = "no MeshSettings"; if (e->mesh < 0) return false;
    *why = "no GlobalLodScale"; if (!e->lod_off) return false;
    *why = "GlobalLodScale is no float"; if (e->lod_type != e->float_type) return false;
    *why = "no way to the live settings"; if (!e->c[e->mesh].ncache) return false;
    *why = "found"; return true;
}
/* the live object of class c, 0 while there is none */
static uint64_t p169_object(const p169_class *c) {
    for (int j = 0; j < c->ncache; j++) { uint64_t o = 0, ti = 0; if (p169_rd(c->cache[j], &o, 8) && o && p169_rd(o + 8, &ti, 8) && ti == c->ti) return o; }
    return 0;
}
/* Neighbouring mappings are one run: it begins with code and goes on for P169_DATA after its last code (a heap that touches the module is not the module). Largest code first */
static void p169_keep(p169_engine *run, uint64_t *code, int *nr, const p169_engine *cur, uint64_t x) {
    if (!cur->nseg || x < 1u << 16) return;
    int at = *nr < P169_RUNS ? (*nr)++ : P169_RUNS - 1; if (at == P169_RUNS - 1 && x <= code[at]) return;
    run[at] = *cur; code[at] = x;
    for (; at > 0 && code[at] > code[at - 1]; at--) { const p169_engine s = run[at]; run[at] = run[at - 1]; run[at - 1] = s; const uint64_t v = code[at]; code[at] = code[at - 1]; code[at - 1] = v; }
}
static bool p169_find(p169_engine *e, const char **why) {
    static p169_engine run[P169_RUNS], cur; int nr = 0; uint64_t code[P169_RUNS] = {0}; memset(run, 0, sizeof run); memset(&cur, 0, sizeof cur); *why = "no Frostbite here";
    FILE *f = fopen("/proc/self/maps", "re"); if (!f) return false;
    char l[512]; uint64_t x = 0, end = 0;
    while (fgets(l, sizeof l, f)) {
        unsigned long long a = 0, b = 0; char p[8] = ""; if (sscanf(l, "%llx-%llx %7s", &a, &b, p) != 3 || p[0] != 'r' || strstr(l, "[v")) continue;
        const bool ex = p[2] == 'x';
        if (cur.nseg && (a - cur.hi > P169_GAP || a >= end)) { p169_keep(run, code, &nr, &cur, x); memset(&cur, 0, sizeof cur); x = 0; }
        if (!cur.nseg) { if (!ex) continue; cur.lo = a; }
        if (ex) { x += b - a; end = b + P169_DATA; }
        cur.hi = b;   /* also of what is cut short below: a neighbour stays a neighbour */
        if (!ex && b > end) b = end;
        if (cur.nseg && cur.seg[cur.nseg - 1].x == ex && cur.seg[cur.nseg - 1].b == a) cur.seg[cur.nseg - 1].b = b;
        else if (cur.nseg < P169_SEGS) cur.seg[cur.nseg++] = (p169_seg){a, b, ex};
    }
    fclose(f); p169_keep(run, code, &nr, &cur, x);
    uint64_t left = 3ull << 29;   /* bytes looked through at most */
    for (int i = 0; i < nr; i++) {
        uint64_t n = 0; for (int k = 0; k < run[i].nseg; k++) n += run[i].seg[k].b - run[i].seg[k].a;
        if (n > left) continue;
        left -= n; const char *w; if (p169_find_in(&run[i], &w)) { *e = run[i]; *why = w; return true; }
        if (strcmp(w, "no Frostbite here")) { *why = w; *e = run[i]; }
    }
    return false;
}
/* Write percent % of what the game has. 1 written, 0 as it should be, -1 no object yet, -2 a value nobody would set. *own: the game's value, *put: the one written */
static int p169_apply(const p169_engine *e, uint32_t percent, float *own, float *put) {
    const uint64_t o = p169_object(&e->c[e->mesh]); float v; if (!o || !p169_rd(o + e->lod_off, &v, 4)) return -1;
    if (*put != 0 && v == *put) return 0;
    if (!isfinite(v) || v < 0.05f || v > 1000.f) return -2;
    const float to = v * (float)percent / 100.f; if (!p169_wr(o + e->lod_off, &to, 4)) return -1;
    *own = v; *put = to; return 1;
}
/* one class's fields worth a line: name=value, a float as one, anything else as a whole number of 4 bytes */
static size_t p169_line(const p169_engine *e, const p169_class *c, char *s, size_t n) {
    const uint64_t o = p169_object(c); char cn[96], f[96]; uint32_t off; uint64_t type; size_t at = (size_t)snprintf(s, n, "%s%s:", p169_name(e, c->name, cn) ? cn : "?", o ? "" : " (no object)");
    for (unsigned k = 0; k < P169_FIELDS && at + 100 < n && p169_field(e, c->list, k, f, &off, &type); k++) {
        if (!p169_word(f)) continue;
        union { float f; int32_t i; } v = {0};
        if (!o || !p169_rd(o + off, &v, 4)) at += (size_t)snprintf(s + at, n - at, " %s", f);
        else if (type == e->float_type) at += (size_t)snprintf(s + at, n - at, " %s=%g", f, (double)v.f);
        else at += (size_t)snprintf(s + at, n - at, " %s=%d", f, v.i);
    }
    return at;
}

static struct { uint32_t percent; void (*say)(const char *); } p169;
static void p169_tell(const char *f, ...) { char s[1000]; va_list v; va_start(v, f); (void)vsnprintf(s, sizeof s, f, v); va_end(v); if (p169.say) p169.say(s); }
static uint64_t p169_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000; }
/* what the engine calls its own, once, so that the next step needs no guess: at most P169_CLASSES lines */
static void p169_list(const p169_engine *e) { char s[900]; for (int c = 0; c < e->nc; c++) { (void)p169_line(e, &e->c[c], s, sizeof s); p169_tell("P169 has %s", s); } }
static void *p169_main(void *arg) {
    (void)arg; (void)pthread_setname_np(pthread_self(), "mc7-detail"); (void)setpriority(PRIO_PROCESS, 0, 10);
    static p169_engine e; const char *why; const uint64_t t0 = p169_ms(); const bool ok = p169_find(&e, &why);
    p169_tell("P169 detail of the meshes: %s in %llu ms, %d classes of settings (MC7_FC_LOD=100 off)", why, (unsigned long long)(p169_ms() - t0), e.nc);
    if (!ok) { if (e.nc && e.float_type) { sleep(60); p169_list(&e); } return NULL; }
    float own = 0, put = 0; unsigned lines = 0; bool listed = false, odd = false;
    for (unsigned s = 0;; s++) {
        const int r = p169_apply(&e, p169.percent, &own, &put);
        if (r == 1 && lines < 6) { lines++; p169_tell("P169 detail of the meshes: GlobalLodScale %g -> %g (%u %%)", (double)own, (double)put, p169.percent); }
        if (r == -2 && !odd) { odd = true; p169_tell("P169 detail of the meshes: GlobalLodScale holds no sensible value; left"); }
        if (!listed && s >= 60) { listed = true; p169_list(&e); }
        sleep(1);
    }
}
static __attribute__((unused)) void p169_start(const char *percent, void (*say)(const char *)) {
    static int once; pthread_attr_t at; pthread_t th; p169.percent = p169_percent(percent); p169.say = say;
    if (once++ || p169.percent == 100) return;
    if (pthread_attr_init(&at)) return;
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED); (void)pthread_create(&th, &at, p169_main, NULL); pthread_attr_destroy(&at);
}
