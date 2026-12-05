#!/usr/bin/env python3
"""Meta operations: save push set 0 on the heap when it outgrows the stack copy.

meta_gfx_start()/meta_gfx_end() (and the compute pair) copy push set 0 into
save_ctx->push_set0.desc_storage[MAX_PUSH_DESCS], a stack array, for
push_set0->desc_count descriptors without a bound. Hogwarts pushes more, so
vkCmdClearDepthStencilImage overflowed the stack and meta_gfx_end's memcpy
read past the thread's stack (SIGSEGV in libc memcpy, lr meta_gfx_end).
"""
import re
from pathlib import Path

root = Path("source/work/mesa/src/panfrost/vulkan")
h = root / "panvk_cmd_meta.h"
s = h.read_text()
m = list(re.finditer(r"^([ \t]*)struct panvk_opaque_desc\s+desc_storage\[[^\]]+\];[^\n]*\n", s, re.M))
if len(m) != 1:
    print("".join(l for l in s.splitlines(True) if "push_set0" in l or "desc_storage" in l or "panvk_cmd_meta_graphics_save_ctx" in l))
assert len(m) == 1, f"header anchor: {len(m)}"
s = s[:m[0].end()] + m[0].group(1) + "struct panvk_opaque_desc *desc_heap;\n" + s[m[0].end():]
h.write_text(s)

save_re = re.compile(
    r"memcpy\(save_ctx->push_set0\.desc_storage,\s*push_set0->descs\.host,\s*"
    r"push_set0->desc_count \* PANVK_DESCRIPTOR_SIZE\);")
save_new = """{
         struct panvk_opaque_desc *dst = save_ctx->push_set0.desc_storage;
         if (push_set0->desc_count > ARRAY_SIZE(save_ctx->push_set0.desc_storage)) {
            dst = save_ctx->push_set0.desc_heap =
               malloc((size_t)push_set0->desc_count * PANVK_DESCRIPTOR_SIZE);
         }
         if (dst)
            memcpy(dst, push_set0->descs.host,
                   (size_t)push_set0->desc_count * PANVK_DESCRIPTOR_SIZE);
         else
            save_ctx->push_set0.desc_count = 0;
      }"""
restore_re = re.compile(
    r"memcpy\(push_set0->descs\.host,\s*save_ctx->push_set0\.desc_storage,\s*"
    r"save_ctx->push_set0\.desc_count \* PANVK_DESCRIPTOR_SIZE\);")
restore_new = """memcpy(push_set0->descs.host,
             save_ctx->push_set0.desc_heap ? save_ctx->push_set0.desc_heap
                                           : save_ctx->push_set0.desc_storage,
             (size_t)save_ctx->push_set0.desc_count * PANVK_DESCRIPTOR_SIZE);"""

total_s = total_r = 0
for f in sorted(root.glob("*.c")):
    t = f.read_text()
    t2, ns = save_re.subn(save_new, t)
    t2, nr = restore_re.subn(restore_new, t2)
    if ns or nr:
        # a save context the caller did not zero must not free garbage
        t2 = t2.replace("   save_ctx->set0 = set0;\n",
                        "   save_ctx->set0 = set0;\n   save_ctx->push_set0.desc_heap = NULL;\n")
        # free the heap copy at the end of each restore function
        t2 = t2.replace(
            "   cmdbuf->state.gfx.vk_meta = false;\n",
            "   free(save_ctx->push_set0.desc_heap);\n   cmdbuf->state.gfx.vk_meta = false;\n")
        f.write_text(t2)
        print(f"{f.name}: save {ns}, restore {nr}")
        total_s += ns; total_r += nr
assert total_s >= 1 and total_r >= 1, "no save/restore found"
