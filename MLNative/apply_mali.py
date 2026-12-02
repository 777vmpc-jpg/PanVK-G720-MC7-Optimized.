#!/usr/bin/env python3
"""Exact upstream overlay. Defaults apply only to ARM Vulkan devices, keep overrides."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def edit(name, pairs):
    p=root/"dm/gfx/vk_android"/name
    s=p.read_text()
    for old,new in pairs:
        if s.count(old)!=1:
            raise SystemExit(f"Unexpected {name}: {old!r}")
        s=s.replace(old,new)
    p.write_text(s)
edit("vka.h", [("extern vka_dev V;", """extern vka_dev V;
/* MLNative: device identity, never fake capabilities. */
static inline int ml_mali(void) { return V.props.vendorID == 0x13b5u; }""")])
edit("vka_exec.c", [('VKA_ENV("DM_VK_CHUNK_PASS", VKA_CHUNK_PASS_DEFAULT)',
                     'VKA_ENV("DM_VK_CHUNK_PASS", ml_mali() ? 0 : VKA_CHUNK_PASS_DEFAULT)')])
edit("vka_dev.c", [
    ('VKA_ENVF("DM_VK_UPLOAD_BATCH_MB", 64.0)', 'VKA_ENVF("DM_VK_UPLOAD_BATCH_MB", ml_mali() ? 32.0 : 64.0)'),
    ('VKA_ENVF("DM_VK_UPLOAD_INFLIGHT_MB", 256.0)', 'VKA_ENVF("DM_VK_UPLOAD_INFLIGHT_MB", ml_mali() ? 96.0 : 256.0)')])
edit("vka_enc.c", [
    ('VKA_ENV("DM_VK_ENC_BATCH", 4096)', 'VKA_ENV("DM_VK_ENC_BATCH", ml_mali() ? 8192 : 4096)'),
    ('VKA_ENV("DM_VK_ENC_SPIN", 200)', 'VKA_ENV("DM_VK_ENC_SPIN", ml_mali() ? 25 : 200)')])
# Apply identical defaults to both prewarm paths, retain memory admission and
# native pipeline ordering. No modification to shaders or shader cache ABI.
p=root/"dm/gfx/vk_android/vka_pso.c"
s=p.read_text()
for old,new,n in [
    ('VKA_ENV("DM_VK_PREWARM_MAX", 8192)', 'VKA_ENV("DM_VK_PREWARM_MAX", ml_mali() ? 1024 : 8192)',2),
    ('VKA_ENV("DM_VK_PREWARM", V.qcom_old ? 0 : 4)', 'VKA_ENV("DM_VK_PREWARM", V.qcom_old ? 0 : ml_mali() ? 1 : 4)',2),
    ('VKA_ENV("DM_VK_PREWARM_MEM_MB", 2048)', 'VKA_ENV("DM_VK_PREWARM_MEM_MB", 2048)',2)]:
    if s.count(old)!=n:
        raise SystemExit(f"Unexpected prewarm sites: {old!r}")
    s=s.replace(old,new)
p.write_text(s)
print("MLNative ARM-specific pass, upload, encoder and prewarm defaults applied.")

# FC27 upstream dual-source coverage, only keys known to this exact host's
# shader map and pixel stage. Rebuild in Prepare; never patch a game library.
profile=root/"dm/games/0100C49025D3E000"
dual=profile/"dual_want.tsv"
before=dual.read_text()
keys={l.strip() for l in before.splitlines() if l.strip() and not l.startswith("#")}
expected={"0d34c6ac020eb776","2f8cf470efdd0618","488191a1b35d5c20","8c3a58176b62918e","ae1e490686acc612","eb182b85889234f4"}
extra={"1029fc461a009a04","49246b24de92903d","7fea71b3931b3a64","b5aae7280a615617","bb5a9abd45b6e603","c2f500667f0b764c","f6f6e6e385786cb7","fd130033fe7e7065"}
pixel={r[3] for l in (profile/"shader_map.tsv").read_text().splitlines() if not l.startswith("#") and len(r:=l.split("\t"))>=4 and r[2]=="pixel"}
if keys!=expected or not (keys|extra)<=pixel:
    raise SystemExit("FC27 profile mismatch")
comments=[l for l in before.splitlines() if l.startswith("#")]
dual.write_text("\n".join(comments+["# Source: seedds/nxnative ab3b3ad13ad6b01f3d7bf827976d1054a7c0eff6"]+sorted(keys|extra))+"\n")
print("FC27: 14 known pixel keys for dual-source translation. Device test required.")

# Inspired by Swap2-Native v0.2.0.2-beta vka_texlimit.h / vka_tex.c (MIT).
# Fault rate is not measured PSI. Use only for the existing reserve hysteresis,
# never for aggressive shrinking or GPU-written image eviction.
edit("vka_tex.c", [
    ("#include <sys/mman.h>", "#include <sys/mman.h>\n#include <sys/resource.h>"),
    ("static void img_limit_update(uint64_t cur_frame) {", """/* Called only under g_tmu. Faults can also be file-backed, not only swap. */
static double ml_fault_pressure(uint64_t now) {
    static uint64_t prev_n, prev_ns;
    static double avg;
    struct rusage u = {0};
    if (getrusage(RUSAGE_SELF, &u) || u.ru_majflt < 0) return -1;
    uint64_t n = (uint64_t)u.ru_majflt;
    if (prev_ns && now > prev_ns && n >= prev_n) {
        double dt = (now - prev_ns) / 1e9;
        double estimate = (double)(n - prev_n) / dt * 0.002;
        if (estimate > 100.0) estimate = 100.0;
        avg += (estimate - avg) * dt / (10.0 + dt);
    }
    prev_n = n; prev_ns = now;
    return avg;
}
static void img_limit_update(uint64_t cur_frame) {"""),
    ("    int was = g_psi.pressed, pressed = env <= 0 ? vktl_psi_update(&g_psi, &cfg, in.psi_some10, in.mem_total, in.mem_avail) : 0;",
     """    double pressure = in.psi_some10;
    if (env <= 0 && cfg.psi && ml_mali() && pressure < 0 && in.mem_total &&
        in.mem_total <= (9ull << 30) && VKA_ENV("ML_IMG_FAULTS", 1)) {
        pressure = ml_fault_pressure(now_ns());
        static int noted;
        if (!noted) { VLOG("MLNative: PSI unavailable; estimated fault pressure for reserve only, not image eviction"); noted = 1; }
    }
    int was = g_psi.pressed, pressed = env <= 0 ? vktl_psi_update(&g_psi, &cfg, pressure, in.mem_total, in.mem_avail) : 0;""")
])

# Prefer ordered rendering for FC27 by default, without overriding saved choices.
p=root/"android/app/src/main/java/dev/nxnative/android/Prefs.java"
s=p.read_text()
old='Recommend.bool(rec(c, titleId, Recommend.PSO_ASYNC), true)'
if s.count(old)!=1: raise SystemExit("Unexpected PSO preference")
s=s.replace(old,'Recommend.bool(rec(c, titleId, Recommend.PSO_ASYNC), !"0100C49025D3E000".equals(titleId))')
p.write_text(s)
# Preserve native compilation gate; keep at most one concurrent compile on ARM
# by default. Explicit environment overrides still win.
edit("vka_pso.c", [
    ('VKA_ENV("DM_VK_PSO_SLOTS", vkpg_cap_default(V.driver_id == VK_DRIVER_ID_MESA_TURNIP))',
     'VKA_ENV("DM_VK_PSO_SLOTS", ml_mali() ? 1 : vkpg_cap_default(V.driver_id == VK_DRIVER_ID_MESA_TURNIP))')
])
