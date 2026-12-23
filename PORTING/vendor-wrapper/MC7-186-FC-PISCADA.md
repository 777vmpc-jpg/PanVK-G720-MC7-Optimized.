# FC 186 single bright pictures in the match
Base 185. Not tested on a device.

- **185 on the device** (two videos, both logs, run with `MC7_FC_LEVEL=60`): light is even over play, close shots, replays and the intro. Each video has one picture (at 160.06 s and 117.69 s) as bright as the game made it, between two at the level. The driver's log counts five such pictures in the match.
- **Cause, since 182**: the recording thread notes when a scene was shown, the present thread compares its own clock with that. When the note came after the clock was read, the unsigned difference was huge and the picture was taken for a video or menu. At 160.06 s there was no stall, at 117.69 s neither. After a stall of over half a second the same happened for one picture.
- **Fix**: a time before the note is no gap, and the curve ends only after half a second and more than 12 pictures without a scene.
- **Other brief changes found in the videos** are touch buttons, phone notifications and score panels.
- **Blur** (reported): in the intro the game itself lowers its scene from 1920x1080 to 1000x568, for moments to 664x376 (`P99`, 12:14:20 to 12:15:30), at about 23 to 28 pictures a second. In play it stays at 1920x1080. Not changed: the size is the game's and the launcher's choice, by the user's decision. Whether single textures are blurred too cannot be told from 718-pixel videos.
