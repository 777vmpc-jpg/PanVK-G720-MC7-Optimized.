# 118.40.211: lighter players, no sudden dark, and the general parts in every game

Base: 118.40.210. Resolution, frame limit, crowd, pitch light and whites are untouched.

| Part | What changed | Off |
|---|---|---|
| P145, `mc7_p145_people.h` | FC 27: until 210 the last step of the picture took a quarter off every middle tone, the pitch's and the players' alike. Now only where green leads by 8 % or more. Everything else (players, kits, faces, stands, boards) gets a lighter curve: a grey of 26 becomes 51 instead of 42, 51 becomes 82 (63), 100 becomes 120 (88), 178 becomes 173 (142); white stays 224. The pitch changes by 1 to 3 % | `MC7_FC_LOOK=0` (the whole look of P122) |
| P106, `test_p106/level.vert` | FC 27: a corner and a replay near the goal went dark of a sudden and came back. The game's own exposure goes down when white boards fill the view, and the driver was allowed to bring the picture up by 1.3 at most where 1.38 to 1.46 was missing. Now 1.5 with a pitch in view, 1.4 without, and twice as fast | `MC7_FC_RAISE=0` |
| P146, `mc7_every_game()` | On Peanuts Native 0.2.2 and later, every game gets the parts that know nothing of a game: texture uploads that share their waits (P110), geometry that does not wait for the pass before it (P111), any fast core for the replay and encoder threads (P113), the light threads on the other cores (P114), the host's slow search and memory reads replaced (P108, P118), its big blocks kept (P78), frame times told to Android (P55) | `MC7_ALL_GAMES=0` |
| Last step | The level and the look are written in one piece, menus take a short way of their own. It costs what 210's did or less (ARM's compiler: 2.41 to 2.40 cycles a pixel, turned copy 0.46 to 0.42, menus 0.67 to 0.34) | |
| P142, P143 | Taken out: the clock measurement has answered (the phone does not react to the request) and the last shaders have arrived. One thread and 16 MB less | |

Not made general, because they change a picture or lean on what one game does: the light, the crowd, anisotropy (P132), buffer checks (P126), kept images (P104), joined passes (P120).

What the two runs of 210 showed: the same driver, half an hour apart, had 45 to 54 fps and then 57 to 60 in the match. In the second the processor was allowed 3.25 GHz instead of 2.5 all the way through and the graphics processor did the same work about a third faster. That is the phone's own power setting, which a driver cannot reach.

The sudden dark, played again over two recorded matches: the pitch was too dark for 0.25 and 1.98 s before, 0.04 and 0.99 s now; too bright for as long as before.

Tested on the desk: the curve pixel by pixel in the host's five last shaders against the same sums in C, that it rises with the input at every strength and never turns, the level against its model, the rule for every game with known and unknown versions and with paths that are none, and every earlier test. Games other than FC 27 and Sparking! ZERO have not been run with it.
