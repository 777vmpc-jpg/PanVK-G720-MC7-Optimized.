# 118.40.204: the replay freeze, and passes that go on

Base: 118.40.203. Host: Peanuts Native 0.2.2.1. Resolution, light and frame limit are untouched.

Measured in the 203 run (same device): Sparking! ZERO's temporal filter 4.42 -> 1.74 ms each time it runs; fights 38.1 pictures a second (36.9 to 37.4 in the 198 and
200 runs), GPU 23.7 ms in the median. FC 27: 716, 330 and 232 ms freezes at the wipes into replays, the GPU busy for 2 ms of the first, 5024 pages read back in it.
Anisotropy (P132): FC 27 never asks for more than 2, Sparking! ZERO once for 8: next to nothing to gain there.

| Part | Game | What changes | Off |
|---|---|---|---|
| P134 | both | Pages of the game the kernel put away and the game came back for are kept in; in a burst the ones around them are read ahead on three threads | `MC7_KEEP=0` |
| P135 | FC 27 | 41 superseded images (226 MiB), not used once in a match, are let go | `MC7_FC_DEAD=0` |
| P130 | FC 27 | The crowd's upload is cut in every piece the host sends; 203 cut one call in five | `MC7_FC_ROWS=0` |
| P133 | Sparking! ZERO | A pass is no longer ended in front of a sample count when no draw after it needs that (14 a frame) | `MC7_MERGE_QUERY=0` |

What P133 and P130 are worth is measured on the device: with and without in turns of 16 frames over 2400 frames, one line in the log ("P121 measured in turns").

Log lines to read: `P134 game memory`, `P105 long frame`, `P133 parts`, `P121 measured`, `P130 crowd uploads`, the host's `dead GPU-written images`.
