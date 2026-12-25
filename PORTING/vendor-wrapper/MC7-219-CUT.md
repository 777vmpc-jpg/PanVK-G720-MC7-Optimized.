# MC7 219: the light at a cut is the game's again (P156 off)

From the 218-WHITE2 run (15:33 and 16:28, `Mali-G720 MC7`, 1080p, one video of three minutes). Not run on a device yet.

## What the video shows

Between play and a scene the light was wrong for about three pictures and then right in one step:

| time in the video | what | middle tones, share of what they are a moment later |
|---|---|---|
| 48.14 to 48.22 s | play to a close shot | 2.8 times too light |
| 130.28 to 130.33 s | play to a close shot | 2.9 to 3.1 times too light |
| 51.12 to 51.16 s | start of the dissolve back into play | down to 0.32, then back |
| 133.18 to 133.26 s | the same | down to 0.30, then back |

The same factor both ways, and in the dissolve the old, frozen picture goes dark with the rest: it is the factor that turns light into the picture, not the scene.

Six earlier videos (215, 216 and before, 217) were put through the same search. In those made before 217, some 120 cuts, what it finds is graphics wiped over the picture and dissolves,
never this. So the game's own exposure is right at a cut, and P156 (217) made it wrong.

## Why

The game's exposure is two numbers: the one the scene is drawn with, and `c3[4].x` in the last step. The device log P156 was built on (174) held only the first, which lags by three pictures.
The second makes up for that. P156 took it for a change of exposure as well, but allowed it only a factor of e; what it was more than that came through as light. That is worked out from the
numbers above and from the log (`P156 exposure`: what it wanted did not jump at those cuts, the picture did); the second number itself has not been recorded picture by picture.

## What changed

- P156 is off (`MC7_FC_EYE=1` turns it on). The two compute shaders are P97's again, as in 216, and nothing is measured or stored for it.
- P158, whites held back in the sun, stays (`MC7_FC_WHITE`), in a form of its own: the six picture shaders read nothing from memory. By ARM's compiler 0.10 cycles a pixel less than in 218.
- With P156 goes what it took from a replay lighter than play (45 % of the difference). P106 still brings such a picture to play's level, as in 214 to 216.
- `P95_MAGIC` is new: the shader library is made once more at the first start.

## Looked at and left alone

- The pitch: 79 98 49 in the goalkeeper's photo, 80 97 39 in play's, and the same from the first to the last minute of the video. No blink in play.
- The little map fades out in about 0.4 s when the ball or players come near it, and comes back. That is the game.
- The marker over the player: in the parts of the video that were enlarged it is there in every picture and goes when the control goes to another player. 712 x 426 is too coarse to say more.
