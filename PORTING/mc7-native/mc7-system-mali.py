#!/usr/bin/env python3
"""Keep system ARM Vulkan usable without pretending placed maps exist."""
from pathlib import Path
import sys,json,re
p,o=map(lambda x:Path(x).resolve(),sys.argv[1:3])
j=p/'android/app/src/main/java'
f=j/'dev/nxnative/android/Readiness.java'
s=f.read_text()
marker='    /** Checked: the host'
i=s.index(marker)
s=s[:i]+'''    // Cherry Mali replay can mirror guest memory through coherent shadow buffers.
    // Require facts from the actual selected driver, not from the device model.
    static boolean maliShadow(Map<String,String> f) {
        if (!"1".equals(f.get("memory.maliStaging")) || !"9".equals(f.get("driver.id"))) return false;
        if (f.containsKey("error") || f.containsKey("unchecked")) return false;
        for (Map.Entry<String,String> e : f.entrySet()) {
            if (!e.getKey().startsWith("memory.type.")) continue;
            String v=e.getValue();
            if (!v.startsWith("flags=")) continue;
            try { if ((Long.decode(v.substring(6).split(",",2)[0]) & 6L)==6L) return true; }
            catch (NumberFormatException ignored) {}
        }
        return false;
    }

'''+s[i:]
marker='            // PEANUTS begin: advertised placed maps that fail a real guest-buffer remap are unusable (#47).'
assert s.count(marker)==1
s=s.replace(marker,'''            // This is a different memory backend, not an advertised placed-map capability.
            if (maliShadow(facts) && compare("1",r.min)>=0 &&
                    (r.fact.equals("ext.VK_EXT_map_memory_placed") || r.fact.equals("feature.memoryMapPlaced") || r.fact.equals("ext.VK_KHR_map_memory2"))) {
                out.add(new Check(r.title, Status.WARNING, "Mali shadow/staging memory is available; placed maps are not required by this backend. Runtime allocation still needs testing.", null, r.fact));
                continue;
            }
'''+marker)
f.write_text(s)
# Keep the native facts honest, including staging auto-detection and memory types.
native=p/'dm/gfx/vk_android/vka_readiness.c'
n=native.read_text()
for key in ('memory.maliStaging','memory.type.%u','mali.initCheck'):
    assert key in n, 'Missing merged Cherry readiness fact: '+key
# Update stale driver-picker advice. Do not force the global or per-game choice.
f=j/'dev/peanuts/ui/MaliDriver.java'
s=f.read_text()
old='return "Games need a PanVK build with placed memory maps, and not every build has them. Check the release notes for your GPU model.";'
assert s.count(old)==1
s=s.replace(old,'return "The integrated Mali engine supports the system driver through shadow/staging memory when available. A compatible custom driver is optional.";')
f.write_text(s)
# Explicit user choices stay intact; no auto-selection of an installed ZIP for a
# Mali game with no saved driver selection and no chosen global driver.
f=j/'dev/nxnative/android/GpuDriver.java'
s=f.read_text()
old='        if (s == null) s = Prefs.recommendedDriver(c, titleId);'
assert s.count(old)==1
s=s.replace(old,'''        if (s == null && dev.peanuts.ui.MaliDriver.arm(Prefs.facts(c,SYSTEM))) return selected(c);
        if (s == null) s = Prefs.recommendedDriver(c, titleId);''')
f.write_text(s)
# Test the Java decision without Android via the existing pure Readiness source
# where possible; source-level guard ensures the native fallback was merged.
dev=(p/'dm/gfx/vk_android/vka_dev.c').read_text()
assert 'V.mali_staging' in dev and 'dlopen("libvulkan.so"' in dev
(o/'system-mali-report.json').write_text(json.dumps({'system_loader':'libvulkan.so','memory_backend':'native Mali shadow/staging','placed_maps':'not fabricated; warning only with reported staging and coherent memory','custom_zip':'optional; explicit selections kept','runtime':'not device-tested'},indent=2))
