#!/usr/bin/env python3
"""MC7 Native prototype: scoped Mali controls + Cherry's 1:1 FSR.
Upstream: igawa6/peanuts-native 8d8214e74b6050cc23cee4f8eccc7d1855d674d4 (MIT)
Cherry reference: skoghostz/cherry-native e378d15adf64812f48a5ea4d8fe9a6eaaef5c1b7 (GPL-3.0)
Mali reference: Elphari97/MaliPeanutGPT 6a7563f172cd1a39a29ee43e1e7ce06e4d815be2
Original copyrights and notices remain in the source tree. Adapted distribution GPL-3.0-or-later.
"""
from pathlib import Path
import sys
r=Path(sys.argv[1]).resolve()
java=r/"android/app/src/main/java/dev/nxnative/android"
def edit(p,old,new):
    t=p.read_text()
    if t.count(old)!=1:
        raise SystemExit("Source drift at "+str(p)+": "+old[:100])
    p.write_text(t.replace(old,new,1))

# Device scope: Xiaomi Poco X7 Pro (rodin); never spoof the Vulkan device.
# The mode is user reversible. Other devices keep upstream defaults.
p=java/"Prefs.java"
edit(p,'''    static boolean classicPasses(Context c, String titleId) { return of(c).getBoolean(gameKey("vk_classic_rp", titleId), false); }''','''    static boolean mc7Target() {
        return "rodin".equalsIgnoreCase(android.os.Build.DEVICE)
            || "2412DPC0AG".equalsIgnoreCase(android.os.Build.MODEL)
            || "POCO X7 Pro".equalsIgnoreCase(android.os.Build.MODEL);
    }
    static boolean mc7ClassicDefault(String titleId) {
        return mc7Target() && ("0100C49025D3E000".equals(titleId)
            || "01007EF00011E000".equals(titleId) || "010075101EF84000".equals(titleId));
    }
    static boolean classicPasses(Context c, String titleId) {
        return of(c).getBoolean(gameKey("vk_classic_rp", titleId), mc7ClassicDefault(titleId));
    }
    static boolean mc7TbufWriteback(Context c, String titleId) {
        return of(c).getBoolean(gameKey("mc7_tbuf_gw", titleId), true);
    }
    static void mc7TbufWriteback(Context c, String titleId, boolean on) {
        of(c).edit().putBoolean(gameKey("mc7_tbuf_gw", titleId), on).commit();
    }''')
p=java/"GameActivity.java"
edit(p,'''        if (Prefs.classicPasses(this, id)) env.add("DM_VK_CLASSIC_RP=1");   // Game settings › Classic render passes''','''        if (Prefs.mc7Target() || Prefs.classicPasses(this, id))
            env.add("DM_VK_CLASSIC_RP=" + (Prefs.classicPasses(this, id) ? 1 : 0));
        if (Prefs.mc7Target()) {
            env.add("DM_VK_TBUF_GW=" + (Prefs.mc7TbufWriteback(this, id) ? 1 : 0));
        }''')
p=java/"GameSettings.java"
edit(p,'''                .says("Less CPU a pass on Qualcomm's driver", "Dynamic rendering"));''','''                .says("Classic passes; Mali compatibility option", "Dynamic rendering"));
        if (Prefs.mc7Target()) advanced.add(new Ui.Setting(a, "GPU", "Mali texel-buffer GPU writeback", null)
                .toggle(a, Prefs.mc7TbufWriteback(a, id), (b, on) -> Prefs.mc7TbufWriteback(a, id, on))
                .says("Preserve GPU-written data (recommended)", "Experimental CPU-copy workaround; may affect lighting or crowd"));''')

# Cherry 347's FSR at 1:1, adapted to Peanuts 0.2.1's separate SGSR/CRT paths.
# No extra pass by default: opt in by choosing FSR and a per-game sharpness.
p=java/"GameUpscaler.java"
edit(p,'''        return java.util.Arrays.asList("DM_VK_NDSR=" + NDSR[m], "DM_VK_NDSR_SHARP=" + s, "DM_VK_FSR=" + (m == MODE_FSR ? 1 : 0), "DM_VK_FSR_SHARP=" + s,''','''        return java.util.Arrays.asList("DM_VK_NDSR=" + NDSR[m], "DM_VK_NDSR_SHARP=" + s, "DM_VK_FSR=" + (m == MODE_FSR ? 1 : 0), "DM_VK_FSR_SHARP=" + s,
                                       "DM_VK_MC7_SHARP11=" + (m == MODE_FSR && ownSharp(c, titleId) && s >= 0 ? 1 : 0),''')
p=r/"dm/gfx/vk_android/vka_present.c"
edit(p,'''    int fsr = blit > 0 && fsr_wanted() && (dw > cw || dh > ch) && (im->usage & VK_IMAGE_USAGE_SAMPLED_BIT)''','''    // MC7: adapted from Cherry Native 347, FSR at native 1:1 with explicit sharpening.
    // Keep the default zero-cost native path; existing per-game sharpness opts in.
    int sharp11 = VKA_ENV("DM_VK_MC7_SHARP11", 0) && dw == cw && dh == ch
        && VKA_ENVF("DM_VK_FSR_SHARP", 0.25) >= 0;
    int fsr = blit > 0 && fsr_wanted() && (dw > cw || dh > ch || sharp11) && (im->usage & VK_IMAGE_USAGE_SAMPLED_BIT)''')
print("MC7 scope: reversible Mali render-pass and texel-buffer controls; opt-in Cherry FSR sharpening.")
