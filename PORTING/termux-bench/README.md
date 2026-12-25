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
