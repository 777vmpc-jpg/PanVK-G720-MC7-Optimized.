#!/usr/bin/env python3
"""R97: one physical push-slot capacity across push and meta state.
Descriptor capacity fix adapted from soulexit/panvk-exynos9611 patch 0001
(commit 18275303acb2eabcb969b2cef260b82723540915, MIT Mesa files).
Preserve R95 capacity (8 slots/logical descriptor); guard all four copies.
"""
from pathlib import Path
import re
import sys

root = Path(sys.argv[1]) / 'src/panfrost/vulkan'
layout = root / 'panvk_descriptor_set_layout.h'
state = root / 'panvk_cmd_desc_state.h'
meta = root / 'panvk_cmd_meta.h'
source = root / 'panvk_vX_cmd_meta.c'

def unique(text, old, new, n=1):
    if text.count(old) != n:
        raise SystemExit(f'R97: expected {n} occurrence(s), found {text.count(old)}: {old[:100]!r}')
    return text.replace(old, new)

l = layout.read_text()
if '#define MAX_PUSH_DESC_SLOTS ' not in l:
    l, n = re.subn(r'(^#define MAX_PUSH_DESCS\s+32\s*$)', r'\1\n/* Logical descriptors may occupy several physical image/sampler slots. */\n#define MAX_PUSH_DESC_SLOTS (MAX_PUSH_DESCS * 8)', l, flags=re.M)
    if n != 1:
        raise SystemExit('R97: MAX_PUSH_DESCS definition not found')
else:
    raise SystemExit('R97: existing slot capacity needs review')
s = state.read_text()
s, n = re.subn(r'(struct panvk_opaque_desc descs)\[MAX_PUSH_DESCS(?:\s*\*\s*8)?\];', r'\1[MAX_PUSH_DESC_SLOTS];', s)
if n != 1:
    raise SystemExit('R97: push storage declaration not found')
m = meta.read_text()
m, n = re.subn(r'desc_storage\[(?:MAX_PUSH_DESCS(?:\s*\*\s*8)?|MAX_PUSH_DESC_SLOTS|ARRAY_SIZE\(\(\(struct panvk_push_set \*\)0\)->descs\))\];', 'desc_storage[MAX_PUSH_DESC_SLOTS];', m)
if n != 2:
    raise SystemExit(f'R97: expected two meta arrays, got {n}')
check = '''
_Static_assert(sizeof(((struct panvk_cmd_meta_compute_save_ctx *)0)->push_set0.desc_storage) ==
               sizeof(((struct panvk_push_set *)0)->descs),
               "compute meta push slots must match push set");
_Static_assert(sizeof(((struct panvk_cmd_meta_graphics_save_ctx *)0)->push_set0.desc_storage) ==
               sizeof(((struct panvk_push_set *)0)->descs),
               "graphics meta push slots must match push set");
'''
marker = 'void panvk_per_arch(cmd_meta_resolve_attachments)('
m = unique(m, marker, check+'\n'+marker)
c = source.read_text()
for stage in ('compute', 'gfx'):
    old = f'''   if (push_set0 && push_set0 == set0) {{
      save_ctx->push_set0.desc_count = push_set0->desc_count;
      save_ctx->push_set0.descs_dev_addr = push_set0->descs.dev;
      save_ctx->push_set0.dirty =
         BITSET_TEST(cmdbuf->state.{stage}.desc_state.dirty_push_sets, 0);
      memcpy(save_ctx->push_set0.desc_storage, push_set0->descs.host,
             push_set0->desc_count * PANVK_DESCRIPTOR_SIZE);
   }}'''
    new = f'''   if (push_set0 && push_set0 == set0) {{
      const unsigned count = push_set0->desc_count;
      if (unlikely(count > ARRAY_SIZE(save_ctx->push_set0.desc_storage) ||
                   (count && !push_set0->descs.host))) {{
         /* Reject invalid state rather than copying beyond a meta context. */
         vk_command_buffer_set_error(&cmdbuf->vk, VK_ERROR_UNKNOWN);
      }} else {{
         save_ctx->push_set0.desc_count = count;
         save_ctx->push_set0.descs_dev_addr = push_set0->descs.dev;
         save_ctx->push_set0.dirty =
            BITSET_TEST(cmdbuf->state.{stage}.desc_state.dirty_push_sets, 0);
         if (count)
            memcpy(save_ctx->push_set0.desc_storage, push_set0->descs.host,
                   (size_t)count * PANVK_DESCRIPTOR_SIZE);
      }}
   }}'''
    c = unique(c, old, new)
    old = f'''   if (save_ctx->push_set0.desc_count) {{
      memcpy(push_set0->descs.host, save_ctx->push_set0.desc_storage,
             save_ctx->push_set0.desc_count * PANVK_DESCRIPTOR_SIZE);
      push_set0->descs.dev = save_ctx->push_set0.descs_dev_addr;
      push_set0->desc_count = save_ctx->push_set0.desc_count;

      if (save_ctx->push_set0.dirty)
         BITSET_SET(cmdbuf->state.{stage}.desc_state.dirty_push_sets, 0);
      else
         BITSET_CLEAR(cmdbuf->state.{stage}.desc_state.dirty_push_sets, 0);
   }}'''
    new = f'''   if (save_ctx->push_set0.desc_count) {{
      const unsigned count = save_ctx->push_set0.desc_count;
      if (unlikely(count > ARRAY_SIZE(save_ctx->push_set0.desc_storage) ||
                   !push_set0 || push_set0 != save_ctx->set0 ||
                   !push_set0->descs.host)) {{
         vk_command_buffer_set_error(&cmdbuf->vk, VK_ERROR_UNKNOWN);
      }} else {{
         memcpy(push_set0->descs.host, save_ctx->push_set0.desc_storage,
                (size_t)count * PANVK_DESCRIPTOR_SIZE);
         push_set0->descs.dev = save_ctx->push_set0.descs_dev_addr;
         push_set0->desc_count = count;

         if (save_ctx->push_set0.dirty)
            BITSET_SET(cmdbuf->state.{stage}.desc_state.dirty_push_sets, 0);
         else
            BITSET_CLEAR(cmdbuf->state.{stage}.desc_state.dirty_push_sets, 0);
      }}
   }}'''
    c = unique(c, old, new)
for p, v in [(layout,l),(state,s),(meta,m),(source,c)]:
    p.write_text(v)
print('R97: shared physical push slots, two compile-time size checks and four checked meta copies')
