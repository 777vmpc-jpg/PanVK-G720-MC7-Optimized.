# The game's pixel shaders timed on the phone, from Termux

`bench.c` draws one 1920x1080 triangle with each shader on the phone's own Vulkan driver and reads GPU time stamps: the shader as the game's host made it and as our driver hands it on
(`drv.c`: P138, P140, the number tests, and P126's rule for uniform buffers), in turns, with three sets of made-up data. When the GPU gives up on a shader, `teste.sh` goes on with the next.
`pack.py` makes the package from a shader dump of the user's own (`MC7_SHADER_DUMP=1`); `teste.sh` with the package behind it is the one file that goes on the phone:

    cc -I../vendor-wrapper -I<vulkan headers> drv.c -o drvc; ./drvc <drv dir> <dump>/*.spv
    python3 -I pack.py <dump> <drv dir> <work> <bench for this PC> <malioc or -> <software GPU's ICD json>
    aarch64-linux-android29-clang -O2 bench.c -o <work>/mc7teste/bench -ldl -lm -s
    (cat teste.sh; tar czf - -C <work> mc7teste) > mc7-teste2.sh

No game shader is or may be in this repository.

What it does not tell: pictures, buffers and light lists are made up, so what a shader costs in the game may differ. Shaders with loops get zeros only. Shaders that write to buffers are
left out: one of them (`041fb02f98ca2833`) stopped the phone's GPU in the first test.

## First test (2026-12-25, Mali-G720 MC7, Android 17)

Termux reaches the phone's Vulkan driver. 94 shaders ran before the GPU stopped. The heaviest, `9d6361aacc5ba0cc` (soft shadows, 24 rounds of two gathers), took 7.6 ms for a full
picture and kept that for 20 seconds without a rest (7.91 at the start, 7.86 at the end): no slowing down by heat in that time. Values below the empty shader's time were cut to 0 and mean
nothing, and the shaders were the game's own, not ours; the second test mends both.

## Second test (2026-12-25, the same phone)

All 285 shaders in 57 seconds, no fault. Milliseconds for a full 1920x1080 picture, the game's shader and ours in turns:

| | the game's | ours |
|---|---|---|
| sum over the shaders, data of zeros | 267.7 | 229.5 |
| `9d6361aacc5ba0cc`, soft shadows | 7.88 | 7.40 |
| `bb549b1e6afd4be6`, `dd6ed39e5704229f` | 7.27, 8.09 | 4.24, 4.03 |
| some twenty materials with light loops (no lights in the data) | about 2.5 | about 1.8 |
| those that mostly read buffers (`41fd2832`, `823314cd`, `d38c69e5`) | 2.6 | 0.9 |
| the rest | | about the same (middle of all above 0.6 ms: 4 % less) |

Against passes timed inside the game in earlier runs (host's number, game / here): `7b5f4966f12f0d08` 0.79 / 0.44 to 0.59, `1e258193e8f8da87` 0.54 / 0.51 to 0.55, `c84d3d1b260dcfcc` 1.61 / 1.34.

79 shaders stand at 0.40 ms whatever they hold: less than their shortest path can take. Why is not known; those numbers are not to be used. "saiu%" was 0 everywhere because the count
asked for was not the exact one (mended).

What a scene spends on which material the test cannot say. The host can (`DM_VK_GPUPROF=400`, `DM_VK_GPUPROF_SPLIT=1`): one picture in 400 with a time for each draw; ours must then leave the
passes alone (`MC7_OVERLAP=0`, `MC7_MERGE=0`). The host's shader numbers and the dump's are tied by the files being the same byte for byte.
