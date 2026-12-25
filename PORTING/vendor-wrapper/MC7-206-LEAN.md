# 118.40.206: the measuring parts out, the double work out

Base: 118.40.205. Host: Peanuts Native 0.2.2.1. Resolution, light, crowd and frame limit are untouched.

Measured in the 205 run (same device, FC 27, 420 s): 47.9 pictures a second in the middle (28 in 204), 35 to 42 in scenes, 2287 MB for the process (3041 in 204), phone cool.
The GPU is what holds a scene back (28 to 30 ms at 1080p, idle 3 to 8 %). The parts below cost time in every frame or at every start and have given their answers.

| Part | What it did | Now |
|---|---|---|
| P121 | Two time stamps and a query reset in every command buffer, four more in every group of texture uploads | out |
| P57, P81 | Two clock reads and shared counters around images, memory, copies, descriptor writes, submits and passes | out |
| P24, P109, P113's line, P115 | Lists of all threads, samples of them, a watch on long submits | out; one scan every 30 s stays, for the threads that get more cores (P114) |
| P116, P117, P123, P136 | Trials: draw by draw timing, a present queue of our own, an early wait, a clock floor (the phone's kernel refuses it) | out |
| P128, P129, P130 | Counts on one picture and on the crowd's uploads, and the row cut, measured twice without a gain | out |
| P137, the thermal worker, allocation samples | One read of the whole memory map (167 ms), sensors every 5 s, log lines | out |
| P96, P103, P112 at the start | The 118 MB shader library read up to three more times and shaders written to the log | out; one read is left, the one that prepares the library |
| Host settings | Sparking! ZERO: one frame in 600 timed (a hitch); both: thread times four times a second, one draw in 16 timed | off; `MC7_GPU_PROF=<n>` still asks for the timed frame |

Still in the log: version, errors, `P105` (pictures a second, long frames), `P23 memory` every 30 s, the host's own lines.
