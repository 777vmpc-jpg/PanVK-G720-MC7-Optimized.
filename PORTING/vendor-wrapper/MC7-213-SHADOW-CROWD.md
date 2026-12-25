# 118.40.213: clearer shadows on the pitch, lighter scenes, an even crowd

Base: 118.40.212. Resolution, frame limit and crowd tables are untouched. All of it is for FC 27 only.

| Part | What changed | Off |
|---|---|---|
| P150, `mc7_p150_shadow_size.h` | The map the game draws the shadows of players and goal into has 1024 x 1024 points; one of them is wider than an arm or a post on the pitch. The driver makes it 1536 x 1536 (half as large again, as asked for, not twice), scales the pass that fills it and makes the materials ask the map for its size. 2.5 MiB more | `MC7_FC_SHADOW_SIZE=0` (1024 to 2048) |
| P148 | With the larger map the edge needs less contrast: 1.2 in place of 1.7, so no stairs along a post | `MC7_FC_SHADOW_EDGE=0` |
| P151, `mc7_p151_far_shade.h` | Close shots, scenes and replays cost 28 to 35 ms of GPU where play costs 15. There, and only there, the people in the stands get their colour worked out once for 2 x 2 pixels (`VK_KHR_fragment_shading_rate`, which the phone's driver has). The picture stays at the size chosen in the app; outlines, players, pitch, goal, boards and ball keep every pixel | `MC7_FC_FAR_SHADE=0` (1: 2 x 1, 2: 2 x 2) |
| P152, `test_p106/level.vert`, `mc7_p145_people.h` | The stands are brought to one light, whatever the camera made of them, up and down. During play (the pitch over half of the picture) nothing gets darker for it. Only true grass takes the pitch's light: green clothes, teal and green boards no longer do. The pitch is a little livelier, with less yellow in it where the game washed it out | `MC7_FC_EVEN=0` (the whole level of P106) |
| P149 | Its line in the log is gone: the phone answered | |

## Checked on the desk

- P150: on a software Vulkan device a leaning post is drawn into the map and looked up. With the game's own map the changed words give the same picture bit for bit; with the larger one the post is nearer to its own shape by 20 to 22 %, in the same place. 14 of the 52 known materials read this map; all 14 are found, valid, and cost the same cycles by ARM's compiler.
- P151: which shaders and pipelines count, and the rate at each draw, against a stand-in for the driver. A simulation on the user's corner photo shows hardly a difference in the stands.
- P152: against the 212 video (1598 pictures): the stands were shown at 54 to 102 of 255 (5 to 95 % of the shots) and are at 64 to 91; the pitch goes from 84 to 86. Over all 28 recordings (16,527 pictures) during play the light stays from 0.99 to 1.08 of what it was (1st to 99th of a hundred), and what is near white went from 4.7 to 4.1 % of the picture.

Not run on a phone. What P151 saves is not known: it depends on how much of those 30 ms is the crowd. The first match may stutter once more, as the changed shaders are compiled again.

In the log: `P150 shadow map: ... made 1536 x 1536`, `P151 ... : on`, `P151 ... pipelines of the stands' people`, `P151 ... draws of people in the stands shaded coarser`.
