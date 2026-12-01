#!/usr/bin/env python3
"""R95: fix native push descriptor backing storage and recycled state."""
from pathlib import Path
import sys
root = Path(sys.argv[1]) / "src/panfrost/vulkan"
def edit(name, old, new, count=1):
    p = root / name
    s = p.read_text()
    if s.count(old) != count:
        raise SystemExit(f"{name}: anchor count {s.count(old)} != {count}: {old[:90]!r}")
    p.write_text(s.replace(old, new))
edit("panvk_cmd_desc_state.h",
     "   struct panvk_opaque_desc descs[MAX_PUSH_DESCS];",
     """   /* MAX_PUSH_DESCS counts Vulkan descriptors, not physical slots.
    * A combined image/sampler can occupy several slots (YCbCr planes).
    * Reserve eight slots per logical descriptor without changing the
    * advertised Vulkan limit. Meta save/restore sizes itself from this array. */
   struct panvk_opaque_desc descs[MAX_PUSH_DESCS * 8];""")
edit("panvk_vX_cmd_desc_state.c",
     """      memset(push_set->descs, 0, sizeof(push_set->descs));""",
     """      /* A recycled set must not retain old layout, GPU address, or dirty
       * range state. The list node is outside this embedded object. */
      memset(&push_set->set, 0, sizeof(push_set->set));
      memset(push_set->descs, 0, sizeof(push_set->descs));""")
edit("panvk_vX_cmd_desc_state.c",
     """   if (desc_state->push_sets[set_idx] == NULL) {
      desc_state->push_sets[set_idx] = &push_set->set;
      push_set->set.descs.host = push_set->descs;
   }""",
     """   if (desc_state->push_sets[set_idx] == NULL)
      desc_state->push_sets[set_idx] = &push_set->set;

   /* Always resolve the CPU backing from the owning push object. R94
    * faulted on a buffer descriptor store with descs.host == NULL. */
   push_set->set.descs.host = push_set->descs;""")
edit("panvk_vX_cmd_desc_state.c",
     """   push_set->layout = set_layout;
   push_set->desc_count = set_layout->desc_count;""",
     """   /* Check physical storage, including multi-plane descriptors, before
    * either direct writes or template writes can overflow the backing. */
   if (unlikely(set_layout->desc_count >
                ARRAY_SIZE(((struct panvk_push_set *)0)->descs))) {
      vk_command_buffer_set_error(&cmdbuf->vk, VK_ERROR_OUT_OF_HOST_MEMORY);
      return;
   }

   push_set->layout = set_layout;
   push_set->desc_count = set_layout->desc_count;""".replace("&cmdbuf->vk", "&cmd->vk"), count=2)
# The template entrypoint names its command buffer cmdbuf, unlike the helper.
p = root / "panvk_vX_cmd_desc_state.c"
s = p.read_text()
mark = "panvk_per_arch(CmdPushDescriptorSetWithTemplate2KHR)("
a, b = s.split(mark, 1)
b = b.replace("vk_command_buffer_set_error(&cmd->vk, VK_ERROR_OUT_OF_HOST_MEMORY);",
              "vk_command_buffer_set_error(&cmdbuf->vk, VK_ERROR_OUT_OF_HOST_MEMORY);")
p.write_text(a + mark + b)
print("R95: push backing restored on every access, recycled header reset, physical slot capacity and both write paths checked")
