# 118.40.214: every match has its own pitch and light

Base: 118.40.213. Resolution, frame limit and crowd tables are untouched. All of it is for FC 27 only.

| Part | What changed | Off |
|---|---|---|
| P153, `test_p106/level.vert` | The pitch is no longer brought to one fixed number. The driver measures what the game makes of the pitch from the play camera (a mean over some ten seconds) and aims for that match's own light: morning, afternoon, night, each stadium. Corners, scenes and replays come near it, but keep some of their own. The stands follow by half. A menu clears it, so the next match starts afresh | `MC7_FC_LIGHT_CS=0` (the way before P106's compute shader) |
| P153, blink on leaving a match | The game stops drawing and holds its last picture; after half a second the driver let go of it, and it stood there as the game made it. Now it keeps its light for as long as it is the match's picture, darkened or not. A loading screen or a video is let go of at once | |
| P153, blink when the pause menu closes | Under the menu no pitch is seen; it was brought up as if the scene had gone dark. Now its level stays | |
| P145, P152, tone | Less strong a green: 5 % less red in place of 15, colours of the grass 8 % nearer to grey. Players, kits and stands a little less bright, dark tones a little deeper | |
| P148, P150, P151 | Gone, as asked for: the larger shadow map, its contrast, and the crowd shaded coarser (it looked blurred). 2.5 MiB less, no second compile of those pipelines | |

## Checked on the desk

- Against the 213 video, the driver's own shader run picture by picture. The pitch on leaving the match (r g b): 213 had 62 99 50, then 132 166 82 (the blink). 214 has 84 111 59 before, during and after.
- When the pause menu closes, 213 had 99 143 73 and came down to 62 99 49 over some ten pictures; 214 has 84 111 59 from the first one. The overlay was rebuilt for this, as the recording has it with 213's light on it.
- Four pitches of different light, one after the other with a menu between: each is shown with its own light, 91 to 110 of 255, steady; a corner 1.45 times as bright as play is shown 6 to 9 % brighter.
- Simulated on the user's recordings, play: see the table.
- Compared with frames of 77 public videos of the Switch 2 version, among them Dortmund, Old Trafford, Madrid and a Champions League night, by day, in the sun and at night. No list of the light of each stadium was found, and not every stadium was looked at: that is why the driver measures each match and has no table.

| Play, median of the pitch (r g b) | the game | 213 | 214 |
|---|---|---|---|
| Day | 97 119 44 | 69 99 37 | 81 101 42 |
| Another match by day, darker | 81 100 34 | 68 97 33 | 73 92 36 |
| Late afternoon | 84 110 48 | 65 97 43 | 73 97 47 |
| Night | 62 96 48 | 55 98 50 | 59 90 50 |

For recordings of builds with a light rule of their own, "the game" is worked back from what was shown and so nearer to the middle than it was (late afternoon, night). All else in play goes from 85 to 73 of 255, in scenes from 96 to 83. Near white: 1.9 to 1.8 % of the picture. Dark (under 20 of 255): 4.3 to 5.3 %.

Cost by ARM's compiler: the last pixel shader 2.56 to 2.64 cycles, the compute shader once per picture.

Not run on a phone. Rain and snow were not in any recording.

In the log: `P153 this match's pitch: light ... by the game, level ...`.
