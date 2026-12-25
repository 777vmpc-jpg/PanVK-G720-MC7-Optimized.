# 118.40.212: no pitch blown out, less glare on skin, crisper shadows

Base: 118.40.211. Resolution, frame limit and crowd tables are untouched.

| Part | What changed | Off |
|---|---|---|
| P147, `test_p106/level.vert`, `mc7_p145_people.h`, `mc7_p103_present.h` | FC 27: in some corners and replays the game shows the grass so bright that it is nearly white. The driver then did not take it for a pitch and left the picture as bright as it was. Now such a pitch counts as one, down to a third of its light, with a level of its own beside the one of players, kits, stands and boards: those are hardly touched when the pitch goes down. A bright green board alone does not count | `MC7_FC_EVEN=0` (the whole level of P106) |
| P147, skin | Skin in full light goes down by 16 % at the top, nothing in the middle tones and nothing in the shade; shirts, also yellow and orange ones, keep their light | `MC7_FC_SKIN=0` (0 to 20) |
| P148, `mc7_p148_shadow_edge.h` | FC 27: the game looks shadows up on a map of 1024 x 1024 and smooths them over four texels: legs and arms run together in a grey patch. The same lookup with more contrast about its middle: an edge is 1.1 texels wide instead of 2.2, in the same place. Same cycles by ARM's compiler | `MC7_FC_SHADOW_EDGE=0` (100 to 300, 170 unless set) |
| P149 | One line in the log: whether the phone's driver offers coarser shading. Nothing uses it yet | |

Checked against every recording there is of this game with the driver (28, 14,929 pictures), 211's rule beside this one's: pictures with a blazing pitch over a large part went from 82 to 61, and the 61 are green boards and the green menu room; skin near white over more than 2 % of the picture from 739 to 0; the light of players and stands stays the same in the middle (1st to 99th of a hundred: 0.96 to 1.09), and nothing was made darker than 0.8. Blinks as in 211.

What stays: where the game itself saturates grass, skin and shirts to the same cream for some 0.2 s at a cut there is nothing to tell them apart by.

Tested on the desk: the level, the two kinds of light and the skin rule pixel by pixel in the host's five last shaders against the same sums in C; the shadow words on a shader made for it and on the 14 of the game's 52 known materials that read the shadow map (36 sums, all valid). Not run on a phone.

## Scenes in a slightly smaller size

Not in this build. The driver can only move the game's own dynamic size, by the GPU times it reads; 178 to 180 did and the size went back and forth between 1000 and 1824 wide. From the 211 run: at 1712x960 or 1592x896 a heavy scene of 30 ms would take some 4.5 to 6 ms less, 33 frames a second would become about 40.
