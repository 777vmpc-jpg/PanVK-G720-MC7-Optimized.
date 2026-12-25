# MC7 220: the light holds still when the boards change (P159), and the game no longer waits for the GPU to give memory back (P160)

From two runs of 219-CUT (17:10 with four measuring extras on, 17:37 without them; `Mali-G720 MC7`, 1080p; four videos). Not run on a device yet.

## The light that swings without a cut (P159)

The three-picture flash at cuts of 218 is gone in the videos. What is left: the picture gets lighter or darker inside a shot. In one video, at 33.5 s, the advertising boards behind the
goalkeeper turn from white to black; in under a second the shirt goes from 0.50 to 0.73. At 22.1 s it goes the other way. The game meters the whole picture, boards included.

The exposure stays the game's own, both numbers of it. What changes is what the game is told it has measured (the module P97 has stood in for since 183):

- at a cut: what was measured, at once;
- inside a shot: it moves by the mean of what the picture's tiles (up to 256) changed by, each held to 0.12, so that a third of the picture that jumps counts for little and a camera that turns counts whole; the rest is closed slowly, quickly in a dissolve;
- menus, two views in turns, and what is not a number: as measured.

The rule on the tiles of the four videos (worked out here from the pictures, not measured on the phone):

| | measured | told |
|---|---|---|
| steps over 0.10 inside shots, four videos | 174 | 59 |
| sum of all steps, four videos | 78 | 42 |

In the two videos looked at one by one nearly all that are left are in wipes and dissolves, a few pictures from a cut. When the boards change the largest step goes from 0.26 to 0.03 (33.5 s) and from 0.49 to 0.05 (22.1 s).
By ARM's compiler the module costs 2.2 cycles for the whole picture. `MC7_FC_STEADY=0` turns it off.

## The hitches in play (P160)

Every one of the 40 to 80 ms pictures in play says `waited for give-backs 17 to 60 ms`: 46 in 142 s of one run (1.7 s in all), 124 in the other (4.8 s). See `mc7_p160_room.h`.
The driver now leaves a pool's address reserved after its give-back, for which the host has a way without the wait for the GPU, `DM_VK_DEFER_FREE=1`. The copy (10 ms on the average of 64)
stays. For every game. `MC7_POOL_ROOM=0` turns it off.

Not mended: a picture of some 30 ms every 5 to 14 in play, where the present thread waits in the queue. No cause proven.

## Looked at and left alone

- What holds the frame rate: the GPU. 13 to 14 ms in menus (57 to 59 fps), 15.6 to 17.8 ms in play (46 to 51), 22 to 31 ms in scenes and replays (31 to 36). Nothing here makes a scene faster.
- The marker over the player: there in 131 of 131 pictures looked at in the 17:37 video.
- The thin bright line around players in the sun: it is in older pictures too.
