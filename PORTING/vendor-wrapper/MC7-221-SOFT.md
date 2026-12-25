# MC7 221: replays and scenes softer (P161), the wait at give-backs really gone (P160), pictures more even (P162)

From the 220-STEADY run (18:02, `Mali-G720 MC7`, 1080p, with the extra `DM_VK_PRESENT_PREWAIT=0`; two pictures of it). 221 has not run on a device yet.

## Replays and scenes (P161)

In the picture of a replay the pitch is at 98 112 64, in play (218) at 79 98 49. The user finds scenes and replays too light, and the sun on the players too strong.
Now a scene has 90 % of the light it had (`MC7_FC_SCENE`), and what is not grass up to 12 % less near white (`MC7_FC_SOFT`). In the test a scene ends at 96 % of its screen value, its whites
at 89 %, and play is the same to the bit.

## What 220 got wrong (P160)

`DM_VK_DEFER_FREE=1` was set in a block the 0.2.3 app never enters, so the wait for the GPU was still there: 92 hitches, 3.7 s in all. It is set where every game on every host comes by now, and a test
runs those lines. The other half, the address that stays reserved, worked on the device.

## Pictures more even (P162)

The user's test of `DM_VK_PRESENT_PREWAIT=0`, beside the 219 run without it (two different matches):

| | 219 | 220 with it |
|---|---|---|
| play, pictures a second | 49.6 | 49.3 |
| play, slowest 5 % of pictures | 31.9 ms | 23.4 ms |
| scenes, pictures a second | 33.5 | 33.4 |
| scenes, slowest 5 % | 48.0 ms | 35.9 ms |

It is the default in FC 27 now; `DM_VK_PRESENT_PREWAIT=1` as an extra puts it back.

Scenes are not faster: the GPU needs 25 ms for one. See the notes for the shaders in `docs/HANDOFF-CLAUDE.md`.
