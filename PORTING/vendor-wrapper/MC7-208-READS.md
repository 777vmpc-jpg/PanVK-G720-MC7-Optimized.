# 118.40.208: FC 27's pixel shaders read their buffers four values at a time

Base: 118.40.207. Host: Peanuts Native 0.2.2.1. Resolution, light, crowd and frame limit are untouched.

Measured in the 207 run (FC 27, 180 s): 47 to 54 pictures a second in the match (GPU 15 to 18 ms), 20 to 27 in the heavy scenes (GPU 33 to 47 ms), 37 to 41 in the others. The replay thread needs 9 to 15 ms of CPU a picture and the encoder 3 to 7: the GPU is what the scenes wait for. P139 counted hardly any overdraw (the main pass covers 0.7 to 0.8 of the screen once), so the time is in what each pixel costs.

| Part | What it does | Off |
|---|---|---|
| P140, `mc7_p140_wide_reads.h` | The main materials read, for every pixel, 54 values of the object's record (292 bytes) and 12 of the matrix of each shadow cascade, each value on its own at an address worked out from bytes. Values of one vec4 now come from one read, at the place of the first of them: constant buffers directly, storage buffers through a second view of the same binding (vec4s, or records that begin with vec4s, which needs `scalarBlockLayout`: enabled with the device when the driver has it). Pixel shaders of FC 27 only | `MC7_FC_READS=0` |
| P139 | Gone; it has answered | |

It takes for granted that the game's buffers begin at a multiple of 16 bytes, which the console's own reads of four values ask for. If one did not, the objects that use it would be lit wrongly: then `MC7_FC_READS=0`.

Not moved: reads past a write to a storage buffer in shaders that write one; compute shaders (they lose registers); the records of two materials that are short of registers.

Counted with Mesa's compiler for this GPU family over 54 of the game's shaders, not measured on the phone: 20 pixel shaders change, for example 78 reads made 24 and 146 made 41. In the main materials the unit that reads memory has 23 to 38 % less to do and the one that shifts and masks 58 to 74 % less. Whether the phone's own compiler already joined some of these reads is not known. The first session after the update compiles the shaders again.

Tested: every changed shader drawn on a software driver over random buffers before and after, the same to the bit (20 of the game's, locally; `test_p140.frag` in the repository, with and without writes, with a loop).
