# MC7 232 SLIDES (118.40.232)

FC 27. Base: 231. The user: the slides around the orange screen stutter, and the bars at the bottom blink when they are about to go.

**P172, the slides.** Measured in the 231 run (host log, "replay thread on a core / waited for a core"), a frame:

| part | work | waiting for a core | GPU | pictures a second |
|---|---|---|---|---|
| loading a match | 6.1 to 8.1 ms | 9.9 to 10.5 ms | 13 to 14 ms | 31 |
| play | 8.0 ms | 0.5 ms | 13 to 14 ms | 57 to 60 |

The game's loader threads fill the four fast cores and P113 keeps `vk-replay` on them. A long run of 221 has the same in some replays on a hot phone: 20 to 30 ms of work, 25 to 65 of waiting.
`mc7_p172_replay_cores.h` reads the thread's times four times a second. Half a second of waiting (a fifth of the time, four fifths of the work) opens all eight cores; the second after is
compared with the half second before, by picture; under 5 % gained it goes back and leaves it for 10 s (then 20, 40, 80, 160). Won: 4 s, then the question again.
`MC7_REPLAY_CORES=0` off. FC 27 only: the pictures counted are its own. While it is at work P165 takes no measure.

`test_p172_replay_cores.c`: the windows of the 231 run (play, menus and scenes stay on the fast cores, loading does not), the way back, a try without gain, and two real threads on one core.
What it gives on the phone is not known from here. It does nothing for single stops of 0.3 to 0.8 s: 180 new textures in one frame, or thousands of pages of memory read back.

**The bars at the bottom.** In 13 recordings since 23 December, 20 or so of 56 ends of play have one to three pictures without the names and stamina bars, then the bars again, then their fade. All of it is
gone, nothing is moved: not the menu stretch (P62, P69), and older than 230 and 231. Not found, not fixed. P173 writes one line for each 8-bit target made during a match (40 at most), to tell
whether the game draws the fading bars into a new texture.

Log: `P172 vk-replay without a core: .. ms a picture .. on the fast cores, .. on all`, `P173 picture ..: 8-bit target ..x.. made`.
