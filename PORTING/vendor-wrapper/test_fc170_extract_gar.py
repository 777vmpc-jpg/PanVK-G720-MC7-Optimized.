"""Extract the unchanged upstream address-memo code from the pinned host checkout."""
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
a = s.index("typedef struct { uint64_t addr, len, sg, vp, run;")
b = s.index("\nstatic uint64_t gpu_addr_run(uint64_t addr, uint64_t len, VkBuffer *buf, VkDeviceSize *off) {", a)
Path(sys.argv[2]).write_text(s[a:b])
