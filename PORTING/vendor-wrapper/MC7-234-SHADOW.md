# MC7 234 SHADOW (118.40.234)

Base: 233. The user: 233 felt worse, the driver should do what "Use fast cores" does by itself; and the shadows of moving players and of the goal on the pitch look jagged and blurred.

## Cores, every game

**233's part never ran.** In both runs of it (FC 11:19, Sparking! ZERO 10:51) `vk-replay` was still locked to cpu 7 by the app: its switch was on, or its own rule for a window that is not in front. P174 stood aside for that.
What the lock costs, Sparking! ZERO, windows with the same GPU time and the same clock of the cores (185 locked, 299 free, the free ones partly of older builds):

| GPU ms / CPU MHz | locked, fps | free, fps |
|---|---|---|
| 16 to 19 / 1300 to 1500 | 37.3 | 46.5 |
| 16 to 19 / 1501 to 1900 | 39.8 | 47.7 |
| 19 to 23 / 1300 to 1500 | 36.6 | 41.5 |
| 23 to 28 / 1300 to 1500 | 32.6 | 37.0 |

**234:** `p174_unlock` looks every 250 ms and undoes all the app set (`vk-replay` back to the four fast cores, `vk-enc` and the game's threads too). The app puts it back every 5 s (every second while not in front), so
at most a quarter of a second in five is left. P174's own measurement then runs as meant, and counts `vk-enc`'s waiting as well. Windows in which P165 moved `vk-enc` do not count. The switch may stay as it is.
Not measured on the phone: 4 to 9 fps is the difference between those windows, not a promise.

## Shadows on the pitch, FC 27

212 and 213 (contrast 1.7; a map of 1536 with contrast 1.2) made no difference the user could see and went out in 214. Found now: **one shader of the 129 that read the shadow map was missed both times**,
`5eaf3662815ee289`, the shadow mask of the whole picture. It keeps the map's size as a whole number, not as a float, and divides its sum by 61, not by 15. On the map of 1536 it went on by the grid of 1024.
(The other whole number, `9d6361aacc5ba0cc`, soft shadows, takes it from a texture's size and not from the constants; it asks the map itself now.)
Its filter worked out on a straight edge (widths in texels of the game's map):

| | edge, 10 to 90 % | biggest jump of light |
|---|---|---|
| the game's own, 1024 | 3.45 | 0.014 |
| 213: 1536, this shader missed | 2.25 | **0.243** (stairs) |
| 2048, asked of the map | 1.75 | 0.028 |
| 234: the same with contrast 1.4 | 1.15 | 0.039 |

**234:** P150 is back with 2048 x 2048 (`MC7_FC_SHADOW_SIZE`, 0 off) and reaches that shader; P148 is back with 1.4 (`MC7_FC_SHADOW_EDGE`, 0 off) and knows its sum. That the shadows seen on the pitch in play come from this
mask is likely (in 81 the players' shadows moved away when its positions were wrong), not proven: no log names it in play.

Checked here: 567 shaders of the game through the driver's chain, 129 changed, no later part (P138, P140, P40, P163, P168) finds anything else, all valid; ARM's compiler: 4145 to 4133 cycles in the sum of all, the mask 1.5 as before;
drawn on a software driver: a post's shadow is a third nearer its own shape, for the materials' way and for the mask's. Memory: 8 MiB a map in place of 2. The map's pass has four times the pixels; its time is mostly its
vertices (0.7 to 4 ms), so some of the GPU's time is given for it, how much is not measured.

Look for in the log: `P174 vk-replay was locked`, `P174 vk-replay, vk-enc and the game's busiest thread stood ready`, `P150 shadow map: ... made 2048 x 2048`, `P148 shadow edges`.
