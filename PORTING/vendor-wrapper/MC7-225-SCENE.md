# MC7 225 SCENE (118.40.225)

Asked for: more pictures a second in the scenes and replays of FC 27, with simpler textures there if that is what it takes.

| Part | What | Switch |
|---|---|---|
| P166, `mc7_p166_scene_shade.h` | In scenes, replays and close shots the big materials (players, pitch, stadium) work their colour out once for 2 x 2 pixels. The picture stays at the size chosen in the app and outlines stay sharp. Play is not touched | `MC7_FC_SCENE_SHADE=0` off, `1` 2 x 1 (more detail, less gain), `2` 2 x 2 (as it comes) |

Left at full detail: the people in the stands (213 did this to them alone, which gained nothing and looked blurred), and materials that cut holes in themselves.

## What to expect

By the profiles of 22 scene pictures of 218 and 219, and by the same match at 720p and 1080p: 20 to 25 % less GPU time in scenes. That is a calculation. It has not been measured on the phone.
The first match after the update may stutter once more, as the changed materials are compiled again.

## Checked here

* Which of the 567 shaders of a dump count: 190 of the 230 big ones, none of the stands' people.
* Pipelines, passes and the rate at each draw against a stand-in for the driver (`test_p166.sh`). The software driver used here does not have the extension.

In the log: `P166 players, pitch and stadium of scenes and replays ...: on`, `P166 ... pipelines of big materials ready for it`.

The light is that of 224 (`MC7-224-EXPO.md`).
