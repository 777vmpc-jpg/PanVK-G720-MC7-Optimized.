# MC7 162: BC7 RGBA8 runtime policy

Based on 161 (f6e66498519feb5d32eb7f6a7c1537b303037f35), using the
actual embedded shader binaries on a POCO with Mali-G720 MC7, Arm r49p1
(0x0c401000). The synthetic 1024x1024 texture contained the same BC7 blocks
for both paths, all eight modes, repeated from a random reference corpus.

| Conversion | Pipeline creation, ms | Submit + wait, ms | RGBA channel MAE |
|---|---:|---:|---:|
| BC7 to RGBA8 | 154.571 | 5.775 | 0.000 |
| BC7 to ASTC | 8696.153 | 1343.957 | 5.677 |

The eight individual BC7 mode references were also exact with RGBA8.
ASTC used 1 MiB vs 4 MiB for decoded RGBA8, but had meaningful errors
in complex blocks. These timings are one synthetic run on device, not
a game FPS claim or proof that arbitrary game content has the same ratio.

Runtime BC7 in emulated NX titles always uses RGBA8 with matching UNORM
or sRGB views. Keep decoded-image representation immutable, the existing
8 MiB upload scratch cap and stripe splitting, and the signed/HDR rules.
Keep other ASTC selections and genuine native ASTC unchanged. Do not
dispatch the BC7 to ETC or ASTC runtime probe and do not compile its ASTC
pipeline. Keep the shader artifacts for offline qualification/research.
No Extra Environment, no APK, no camera, exposure, crowd or game-profile
edits. In-game GPU memory, visual verification and frame pacing remain
required after CI. A device test should check both the format masks and
the actual texture upload timings.
