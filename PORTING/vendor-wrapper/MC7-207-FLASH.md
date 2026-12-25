# 118.40.207: a white flash in replays, lighter texture reads, one count of a scene

Base: 118.40.206. Host: Peanuts Native 0.2.2.1. Resolution, crowd and frame limit are untouched.

Measured in the 206 run (FC 27, 110 s): 46.5 to 48.7 pictures a second in the match, as in 205; 23 to 26 in the scenes at the end, where the GPU works 35 ms a picture at 1080p. The clean-up of 206 gave no frame rate of its own.

| Part | What it does | Off |
|---|---|---|
| P106, `test_p106/level.vert -DLIGHT` | A difference of more than 0.04 that two pictures running ask for alike is closed by half a picture when the picture is too bright, by 0.15 when it is too dark. Until now at most 0.012 a picture: in one dissolve of the 201 video the picture stood up to 34 % too bright for 0.67 s. Points of a card wiped over the picture (bright, and the same as the one beside them) count for nothing | `MC7_FC_LIGHT_CS=0` (the older way) |
| P106 log | `the game's picture was nearly white for N ms`: a white of the game's own, so the log tells it from ours; 60 lines at most | |
| P138, `mc7_p138_coords.h` | The host puts a test for a number before every texture coordinate, and P40 writes it as bit arithmetic. In FC 27's pixel shaders the reads take the coordinate as it came. Every other test stays (exposure, light) | `MC7_FC_COORDS=0` |
| P139, `mc7_p139_costs.h` | Three pictures a session in scenes or replays, 8 s apart: the pixels of each draw in the wide passes, summed by shader, ten lines each. Then it takes itself out | `MC7_FC_COSTS=0` |

P138 counted with Mesa's compiler for this GPU family, not measured on the phone: the scenes' three main materials need 6 to 11 % less of the unit that shifts, masks and divides and 4 to 5 % less of the converting one; the temporal filter 23 and 8 %. Expected: 0.5 to 1 ms of the 35 of such a scene.
