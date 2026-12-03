#!/usr/bin/env python3
"""Apply MC7 readiness correction to exact reviewed Mali Lab source.
No changes to the Vulkan driver or hardware feature facts."""
from pathlib import Path
import sys
root = Path(sys.argv[1]).resolve()
path = root / "android/app/src/main/java/dev/nxnative/android/Readiness.java"
src = path.read_text(encoding="utf-8")
def add_once(src, anchor, addition):
    if src.count(anchor) != 1:
        raise SystemExit("Unexpected source revision: " + anchor)
    return src.replace(anchor, addition + anchor, 1)
src = add_once(src, "    /** Checked: the host's needs, then the game's rows.", "    private static boolean maliStagingSelected(Map<String, String> f) {\n        if (f.containsKey(\"error\") || f.containsKey(\"unchecked\") ||\n                !\"9\".equals(f.get(\"driver.id\")) ||\n                !\"0x13b5\".equalsIgnoreCase(f.get(\"gpu.vendor\")) ||\n                !\"1\".equals(f.get(\"memory.maliStaging\")) ||\n                !\"1\".equals(f.get(\"feature.bufferDeviceAddress\"))) return false;\n        // Vulkan HOST_VISIBLE (0x2) and HOST_COHERENT (0x4).\n        for (Map.Entry<String, String> e : f.entrySet()) {\n            if (!e.getKey().matches(\"memory\\\\.type\\\\.[0-9]+\")) continue;\n            String value = e.getValue();\n            if (!value.startsWith(\"flags=\")) continue;\n            int comma = value.indexOf(',');\n            if (comma < 0) continue;\n            try {\n                if ((Long.decode(value.substring(6, comma)) & 6L) == 6L) return true;\n            } catch (NumberFormatException ignored) { /* malformed fact is not evidence */ }\n        }\n        return false;\n    }\n\n")
src = add_once(src, "            if (\"1\".equals(facts.get(\"memory.fdAlias\")) && compare(\"1\", r.min) >= 0 &&", "            // Mali staging is an alternative host memory backend, not a Vulkan extension.\n            // Accept the selected backend only for ARM's driver and its required memory features.\n            if (maliStagingSelected(facts) && compare(\"1\", r.min) >= 0 &&\n                    (r.fact.equals(\"ext.VK_EXT_map_memory_placed\") ||\n                     r.fact.equals(\"feature.memoryMapPlaced\"))) {\n                if (!seen.contains(\"mc7.maliStaging.backend\")) {\n                    seen.add(\"mc7.maliStaging.backend\");\n                    out.add(new Check(\"Mali staging\", Status.PASS,\n                            \"Mali staging selected: this host uses shadow buffers instead of placed maps. Gameplay is not tested by readiness.\", null));\n                }\n                continue;\n            }\n")
path.write_text(src, encoding="utf-8")
print("MC7 Mali staging readiness patch applied")
