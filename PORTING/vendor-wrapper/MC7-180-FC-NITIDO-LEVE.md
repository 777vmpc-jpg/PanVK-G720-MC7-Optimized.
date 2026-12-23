# FC 180 sharper players, softer whites
Base 179. Not tested on a device.

- **179 on the device** (host and display log): the tone curve and the menu zoom took effect, and the user is content with the menu. Play held 59-60 fps, but still drawn at 1000x568 nearly all the time: the factor moved too little (215 to 191 %), and at those times the game does not go back up. That is the soft picture of the players.
- **Resolution** (`mc7_p101_scene.h`): steered by the size the game draws instead of by the frame rate alone. Play wants 1472 wide, 1328 to 1712 as the frame rate allows (down under 53 fps, up from 58); replays and close shots 1328, 1176 to 1472 (down under 27, up from 37). The factor goes down while the scene is narrower than wanted and up while it is wider. In replays it may go under 100 % (to 60): in the 177 run the real 33 ms already sent the game to 1000 wide. `MC7_FC_GPU_SCALE=<percent>` fixes it, 100 off.
- **Sharpening** (`mc7_p102_sharp.h`): the pixel shader that ends the HDR picture (`ab2b6579dacf38a0`, its words came with the 179 log) enlarges the scene with one bilinear read. That read is now five, with the edges steepened and held between the darkest and the brightest of the five: no halos. `MC7_FC_SHARP=<percent>`, default 80, 0 off. The cost is four more reads a pixel in one full-screen draw.
- **Whites** (`mc7_p101_tone.h`): the shoulder starts at 45 % instead of 55 and ends at 72 % instead of 80. `MC7_FC_HILIGHT=<top in percent>`, 0 off.
- **Checks**: pace simulated against games with different limits (play about 57 fps at 1712 wide, replays about 34 fps at 1328); the sharpened shader drawn on a software device against the same written in GLSL; the real shader patched and validated.
- **Not fixed**: the half second when a player appears and the stutter while a match loads.
- **Log**: `P101 resolution` (wanted widths), `P101 FC tone shader`, `P102 FC picture sharpened`.
- Unchanged: menu zoom, exposure, textures, camera, light sets, crowd decisions.
