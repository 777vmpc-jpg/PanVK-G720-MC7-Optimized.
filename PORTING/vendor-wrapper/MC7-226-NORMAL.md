# MC7 226 NORMAL (118.40.226)

Asked for: back to the normal standard, since the 2 x 2 squares of 225 gained nothing.

The driver code is that of 224 with a new version number: every pixel coloured at full detail in play, scenes and replays, light as approved in 221, the exposure guard in. P166 (`MC7_FC_SCENE_SHADE`) is removed with its tests.

## What 225 showed on the phone

Scenes stayed at 25 to 41 ms of GPU and 24 to 38 pictures a second. The 20 to 25 % expected was a calculation, and it was wrong.

## Where scenes spend their time

From logs already in hand (83 and 51 profiled pictures of two sessions of 219), nothing new measured:

* A scene draws 2.6 to 2.8 million vertices, play 1.0 to 1.1 million. GPU time follows them: 16 ms + 2.8 to 2.9 ms per million (r2 0.51 and 0.58). That accounts for about half of the difference between scenes and play.
* The GPU is the limit: its time is about 26 ms of a 32 ms picture. The clock is not lower in scenes: the last full-screen pass takes 1.36 ms in both.
* Late in a long session that same pass takes 1.80 ms: the GPU runs about a quarter slower when the phone is warm.
* In the opening ceremony recording also takes 18 to 27 ms a picture on the CPU.

No frame rate gain is claimed for this version.
