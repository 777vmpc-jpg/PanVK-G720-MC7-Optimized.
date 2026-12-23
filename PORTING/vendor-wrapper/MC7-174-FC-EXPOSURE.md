# FC 174 exposure
Base 173. Not tested on a device.

- **What the 173 video shows**: at the cut to the wide match camera the mean brightness goes from 137 to 204, 237 a third of a second later, then back to about 140 over two seconds. Eye adaptation starting from a wrong value, not a wrong sky or grass texture. The 173 log confirms P95 (48 shaders, no SRC1 line left).
- **Probable cause**: two compute shaders, `a1181f933d1a660e` (256 threads a group, 135 groups: by its shape the luminance histogram) and `595d7a47ad27b74b` (one group: its reduction). They use 32-lane warps; the host runs them on Mali as subgroups of one lane, where every thread is lane 0. Inferred from shape and dispatch counts: their code has not been seen.
- **P96** (`mc7_p96_warp32.h`): in P95's private library those two get a base module with lane = thread index & 63 and with shuffles and ballots through workgroup memory. Only when every such operation is proven to be reached by the whole group (a barrier some threads skip hangs the GPU) and the validator accepts it; otherwise the module stays as it was.
- Switches: `MC7_FC_WARP32=0` off, `=all` every compute shader with subgroup operations; `MC7_FC_WARP32_DUMP=0` keeps the two original modules out of the display log.
- **Diagnostics**: 172's trace of every texture is replaced by the two shaders' buffers and their readers (`DM_VK_SB_PEEK`, `DM_VK_SB_WATCH`).
- Unchanged: crowd mirror, menus, textures, resolution, camera, light sets, host memos.

The display log now holds two small game shaders (`P96 <key>.zst`, base64): do not post it publicly or commit it.

Lines to read first: `P96 FC exposure shader ...: 32-lane warps kept` (or `left as it was: <reason>`), then the host's `sb peek` and `sb watch`.
