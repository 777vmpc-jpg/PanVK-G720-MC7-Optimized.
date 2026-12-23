# FC 175 exposure
Base 174. Not tested on a device.

- **What the 174 log shows**: P96 refused both exposure shaders ("a ballot some threads skip"), so 174 looked like 173. The log carried their code, which settles what they do: `a1181f933d1a660e` averages a block of the frame into a tile (mean colour, mean log luminance), `595d7a47ad27b74b` averages the tiles into one texel. Not a histogram, as 174's note guessed.
- **Defect**: both add up 32-lane warps, then join the eight warps through workgroup memory. As one-lane subgroups nothing is added: a tile is one thread's four samples, and the screen's average is one tile of the first 32.
- **P97** (`mc7_p97_exposure.h`): our own modules with the same sums in the same order and no subgroups (`test_p97/tile.comp`, `mean.comp`, embedded by `embed.py`). Used only when size and hash of the pack's module are the reviewed ones; otherwise P96, otherwise as before. `MC7_FC_WARP32=0` off.
- **Checks**: an interpreter with 32-lane warps in 64-lane subgroups gave bit-identical results for the pack's modules and ours (outside the repo: the originals are game data); `test_p97.sh` runs ours on a software device against plain averages.
- **Diagnostics**: fewer buffer lines (1500), the constants of the second shader, and the code of the four other FC compute shaders that run as one lane (`P96 <key>.zst`), to see which of them are wrong too. That log holds game shaders: do not publish or commit it.
- Unchanged: crowd mirror, menus, textures, resolution, camera, light sets, host memos.
