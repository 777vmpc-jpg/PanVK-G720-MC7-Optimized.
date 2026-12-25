# The game's pixel shaders timed on the phone, from Termux

`bench.c` draws one 1920x1080 triangle with each shader on the phone's own Vulkan driver and reads GPU time stamps; then it runs the heaviest one for 20 seconds to see whether the
GPU keeps its speed. `pack.py` makes the package from a shader dump of the user's own (`MC7_SHADER_DUMP=1`); `teste.sh` with the package behind it is the one file that goes on the phone:

    python3 -I pack.py <dump> <work> <bench for this PC> <malioc or -> <software GPU's ICD json>
    aarch64-linux-android29-clang -O2 bench.c -o <work>/mc7teste/bench -ldl -lm -s
    (cat teste.sh; tar czf - -C <work> mc7teste) > mc7-teste.sh

No game shader is or may be in this repository.

What it does not tell: pictures, buffers and light lists are made up. Shaders with loops get zeros, so their loops end at once: compare those only with themselves. Everything else gets
ones. Pack leaves out what does not end on the software GPU with the same data.
