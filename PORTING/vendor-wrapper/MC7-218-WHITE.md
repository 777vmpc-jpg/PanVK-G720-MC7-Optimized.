# MC7 218: no generated pictures, the line-up before a match, whites in the sun (P158)

From the 217 run (14:36, `Mali-G720 MC7`, 1080p). Not run on a device yet.

## P157 is out

217 had one generated picture put between two of the game's in cutscenes. It cost far more than was worked out here. The game's own pictures a second, by what the GPU needed for one:

| GPU for the game's picture | 216 | 217 with generation on |
|---|---|---|
| 15 to 17.5 ms | 47.6 | 36.4 |
| 17.5 to 22 ms | 42.6 | 31.0 |
| 22 to 27 ms | 35.4 | 24.1 |
| 27 to 33 ms | 29.7 | 21.2 |

(Means over the host's 5 second lines, two runs of different matches.) That is 9 to 14 ms a picture, not the 4 to 10 of `MC7-217-EYE.md`. The panel also went from 120 to 60 Hz a minute
and a half in, where nothing can be put between any more ("no refresh left for a generated frame"), and about 200 MB less memory was free. A picture between two others also draws the marker over
a player and the score where neither of them has it; whether that was the marker "gone wrong" of the report the log does not say. The code is removed.

## The line-up before a match was lighter than the game has it: 217's own mistake

P156 learned the light of play from anything that had play's passes for ten pictures. While the match was loaded 49 pictures had, at an exposure of -5.63; the sunny line-up after it stands
at -7.8. Other cameras are kept nearer to play's, so the whole line-up was brought up, by 12 % and, for shots a little less bright, up to half as much again. Now only a shot that has stood
for 90 pictures counts as play, a play that is quite another starts anew, and other cameras are only ever brought down: one that has more light than play gives back 45 % of it.
The lowest exposure is taken from the game as well (-8.03 in this run, -7.80 was assumed). `test_p156_run.c` has that loading screen and line-up now.

## P158: a white shirt or a face in the sun

In the user's pictures of 217 the white shirts have no folds and a face on the sunny side is pale; the same corner from the shady side is fine. The game's colour table and the present's
curve only flatten what comes in too light. In the six shaders P156 already changes, all three parts of a colour now get `(1+x^4)^(-0.1)`, x its mean over 0.36, before the table:
the pitch keeps 99.8 %, half of white 86 %, a shirt in the sun 66 %. 0.36 is about twice the mean light the game exposes for (its -1.35 and its last factor of 0.5). How it looks on the
screen has not been seen: the game's table is not in the dump. `MC7_FC_WHITE=0` off, up to 80; 40 when not set.

Cost by ARM's compiler: 0.12 cycles of arithmetic a pixel more, some 0.03 ms at 1080p.

## Not changed

The crowd's tables behave as in 216 (three found, the rest never written by the GPU as far as the log shows). The run read a million pages back from storage in seven minutes, with 430 to 560 MB
free: the stops of 0.2 to 1.1 s stand beside those. Most of them came with loading; the generator's memory made it worse.

`PORTING/termux-bench` times the game's pixel shaders on the phone's own GPU.

## WHITE2

The first 218 (`118.40.218-WHITE-ID9`) kept 217's mark (`P95_MAGIC`) on the finished shader library, so a phone that had run 217 would have gone on with 217's modules in it: no line-up fix.
`118.40.218-WHITE2-ID9` has a new mark, and the library is made once more at the first start.
