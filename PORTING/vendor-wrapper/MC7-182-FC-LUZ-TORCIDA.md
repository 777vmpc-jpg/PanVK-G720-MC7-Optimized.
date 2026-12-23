# FC 182 light at the host's last step, faster crowd search
Base 181. Not tested on a device.

- **Light** (`mc7_p103_present.h`, `mc7_p101_scene.h`): the 181 run with `MC7_FC_REPLAY=40` shows that the game's shader patched since 179 does not decide what is on the screen: the log has 1851 frames drawn with the replays' curve, the photos have 255 where 102 was the limit. The curve now sits in the host's own present shader (SGSR 1, FSR 1, CRT, plain turned copy), the last step before the screen. Those shaders are recognised by their exact words; anything else is left alone.
- Replays, cutscenes, close shots: bends at 40 %, white ends at 72 % of the screen's scale (184 of 255). Play: 70 to 87 %. Menus, videos, loading screens and the launcher's overlay: as they were. Scores and text are in the picture by then and are held too.
- `MC7_FC_REPLAY=<40 to 99>`, `MC7_FC_HILIGHT=<50 to 99>`, 0 off, as before.
- Gone: the patch of the tone shader in the private library and the sharpening (P102, `MC7_FC_SHARP`): neither reached the screen, both cost GPU time.
- **Crowd search** (`mc7_tm_scan178.h`, `mc7_tbuf_mirror.h`, `CROWD164-search.patch`): each of a match's first searches took 80 to 105 ms, about three quarters of it separate 8-byte reads of the host's upload buffer, which is not cached for reading. It is copied once and searched in the copy; the words of guest memory are read once into a table. Same search, same answers: 561 random searches answer as 181 does.
- Resolution, camera, textures, exposure, menu zoom and crowd decisions unchanged.
- **Not changed**: with the crowd in view at 1080p the GPU needs 23 to 42 ms a frame. That is the scene itself, not this search.
- **Log**: `P103 host's last step`, `P103 pictures put on the screen so far`, and once the words of two later passes of the game (`P103 6c1b070417bfd32e.zst`, `P103 4818965724d6d261.zst`).
