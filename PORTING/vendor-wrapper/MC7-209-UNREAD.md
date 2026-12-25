# 118.40.209: a picture nobody sees is not drawn; how fast the GPU is let run

Base: 118.40.208. Host: Peanuts Native 0.2.2.1. Resolution, light, crowd and frame limit are untouched.

Measured in the 208 run (FC 27, Bilinear upscaler): 50 to 53 pictures a second in the match, 58 to 60 in the menus, 19 to 28 in the heavy scenes (GPU 32 to 43 ms). P140 halved the buffer reads and the pictures a second did not change; Bilinear saves about 0.8 ms of a frame. The phone was cool.

| Part | What it does | Off |
|---|---|---|
| P141, `mc7_p141_unread.h` | FC 27 draws the finished scene twice a frame, full screen: once without the interface, for whoever wants it, and once with it. The first (1.1 ms in the older profile) is drawn over, by a clear or by the second, before anything reads it. Every use of that picture is followed (samples, copies, passes, other command buffers, the thread that presents); after 240 in a row that nothing used, its pass is left out. The first use after that shows one old picture, says so in the log and brings the drawing back; after three such cases it stays on for the run | `MC7_FC_UNREAD=0` |
| P138, P140 | Three materials (`02a38d2de8db3a9c`, `42216138837f0759`, `e8168b95c6eede16`, the driver's numbers) keep their buffer reads, the last its texture reads too: the changes took them past 32 registers, and the GPU then keeps half as many pixels in flight. Counted with ARM's offline compiler; the arithmetic is the same either way | |
| P142, `mc7_p142_clock.h` | Every full-screen pass takes 3 to 8 times what ARM's compiler counts for a G720 MC7 at 1300 MHz, a plain copy too: the clock or the memory is far slower than on paper. Twelve times in the first two and a half minutes, then once a minute for ten, a known amount of arithmetic (about half a millisecond) runs behind one of the game's submissions and gives the clock; three times a copy of 8 MB gives the memory's speed. In half of the first twelve the phone is asked for more GPU speed with Android 16's own call for it. Kept only if the clock was at least 4 % higher, dropped when it no longer is | `MC7_FC_CLOCK=0`; `MC7_FC_BOOST=0` for the request alone |
| P143, `mc7_p143_unknown.h` | The modules of eleven heavy pixel shaders known only by number go to the log once, to be made cheaper in a later build. Read only | `MC7_FC_DUMP=0` |

Tested on the desk: P141 with 61 random runs of every way the picture is or could be used, everything ever read compared with and without the part (only the frames in which such a use begins again may differ), and its recognition on the game's own modules, locally; P142 on a software driver in five ways (with, without and with half of the phone's calls, and a device that goes away in the middle).
