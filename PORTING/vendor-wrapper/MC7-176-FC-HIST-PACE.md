# FC 176 histogram and pacing
Base 175. Not tested on a device.

- **175 on the device**: P97 replaced both exposure modules and the exposure was stable in the video.
- **P98** (`test_p97/hist.comp`): the pack's `0e63b702d529782e` counts a 16x16 tile's pixel values in 256 bins and adds them to a histogram. Its lanes add up among themselves when they name one address (never, on real 32-lane warps); as one-lane subgroups every shuffle returns the own value and each count was added 32 times. An interpreter run of the pack's module (64 lanes against one lane) shows the factor, and ours gives the same results as the pack's with 64 lanes. Which pass reads the histogram is not known, so the visible effect is unknown.
- The other three one-lane compute shaders take their per-thread paths when the ballot is not full: left alone.
- **Pacing (experiment)**: FC on 0.2.2.1 gets `DM_VK_FRAME_RATE=0`. In the 175 log, on the 120 Hz panel, frames were on screen for 2 or 4 or more refreshes and never 3, with the host's 60 Hz window vote on. Without the vote a frame a little late may take 25 ms instead of 33 ms; pacing may look less even. `DM_VK_FRAME_RATE=1` restores it. The pace lines of the next log say whether it did anything.
- **Diagnostics off**: buffer peeks and watch, render-target log and the shader dump (`MC7_FC_WARP32_DUMP=1` brings the dump back). A small saving, not measured.
- **Checks**: `test_p97.sh` now also runs the histogram module on a software device against plain counting; `test_p95_dual_all.c` covers the module filter.
- **The larger FPS lever is not in the driver**: FC runs docked (1080p) unless the app says otherwise. Peanuts' Console mode "Handheld" draws up to 720p. Left to the user.
- Unchanged: crowd mirror, menus, textures, resolution, camera, light sets, host memos.
