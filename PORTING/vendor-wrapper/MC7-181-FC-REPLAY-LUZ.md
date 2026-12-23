# FC 181 resolution left alone, softer light in replays
Base 180. Not tested on a device.

- **Resolution**: 177 to 180 scaled the GPU time stamps the game reads. In the 180 run the scene jumped between 1000 and 1824 wide all the time. All of that is removed (`MC7_FC_GPU_SCALE` is gone too): the game picks its size as on the stock launcher, and the launcher's console mode (`DM_OPMODE`) is kept when it sets one; without one the docked mode stays the default, as before.
- **Crowd**: the 177 video, near the game's own size, shows it sharp; it went soft with 178's small sizes. 180's sharpening (P102) is off unless asked for (`MC7_FC_SHARP=80`), since it roughens the crowd where the scene is not enlarged.
- **Light in replays, cutscenes, close shots** (`mc7_p101_tone.h`, `mc7_p101_scene.h`): the shader that ends the picture writes light, not screen values (it ends by decoding sRGB), so 180's 72 % showed as 221 of 255. These scenes now have a curve of their own, given in screen terms: bends at 40 %, white ends at 72 % (184 of 255). On four frames of the 177/178 videos the mean goes from 133/123/90/93 to 105/108/82/84, dark parts unchanged. `MC7_FC_REPLAY=<percent>`, 40 to 99, 0 off.
- How the shader knows: the driver recognises these scenes by their depth prepass (of the scene's own size) and draws the finishing triangle, which has no depth image, with a viewport of one depth: 0.6 play, 0.7 replay. `gl_FragCoord.z` carries it. Leaving a replay it fades over eight frames.
- Play and menus keep the 180 curve; menu zoom, exposure, textures, camera, light sets and crowd decisions unchanged.
- **Expect** fewer frames a second than 179/180 in 1080p: the size is the game's again.
- **Not fixed**: the half second when a player appears and the stutter while a match loads.
- **Log**: `P101 FC tone shader`, `P101 frames shown so far: play N, replays and close shots M`, `P99 FC scene passes by size`.
