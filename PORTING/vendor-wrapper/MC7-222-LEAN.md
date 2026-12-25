# MC7 222: FC 27's heaviest pixel shaders do less for the same picture (P163)

From two runs of 221-SOFT (18:48 and 19:08, `Mali-G720 MC7`, 1080p). 222 has not run on a device yet: every gain below is counted, not measured. The light is 221's, untouched.

## What it is

The GPU needs 25 ms for a picture of a scene; 88 % of that is the main pass, 70 % eleven pixel shaders. Each fetch by pixel in them asks for the texture's resolution scale through a helper with three
ways out, several times in every loop. The host writes 1.0 there and nothing else unless `DM_RES_SCALE` is in use. P163 puts the 1.0 in and lets Khronos's optimizer, already in the driver, take away what can
no longer happen. With `DM_RES_SCALE` other than 1 it stays off. `MC7_FC_LEAN=0` as an extra turns it off.

178 of the 298 pixel shaders of the user's dump change. ARM's compiler (cycles a pixel, all ways counted), before and after:

| shader | sums | loads and stores |
|---|---|---|
| 7bfafd11 | 15.30 to 10.50 | 70.7 to 29.1 |
| 95a95d7d | 16.43 to 11.93 | 93.3 to 52.1 |
| 461619b8 | 10.15 to 8.90 | 32.2 to 24.2 |
| 2599da99 | 10.09 to 8.91 | 33.4 to 25.1 |
| f3c0793a | 9.30 to 8.20 | 42.6 to 34.8 |
| 3866222f | 13.48 to 12.10 | 66.2 to 56.0 |
| 1807d19f | 10.47 to 10.02 | 51.1 to 43.3 |
| 8d81d5aa | 14.20 to 12.79 | 75.6 to 66.5 |
| b430be65 | 13.03 to 11.69 | 88.0 to 81.0 |
| 4b43f301 | 15.70 to 14.63 | 112 to 104 |

None costs more and none goes from 32 registers to 64; 15 need fewer. For a scene that is some 10 to 15 % of the GPU's time.

## The same picture

171 of the 178 drawn before and after on a software driver with made-up data: of 8 million values some 230 differ, by a hundred-thousandth at the most. 582 variants of the shaders whose rare ways
that data did not reach, with their ifs turned round at random: the same to a millionth (one reads a value never written and differs from itself). Seven were not compared: four use what the test cannot give them,
three do not end with made-up data.

## The first start

The work takes 60 ms a shader on a PC core, some 10 s in all beside the loading, once: what comes out is kept in the app's own cache and read (0.04 s) from the second start on.

## Why a long session gets slower

In the 19:08 run (22 minutes) the same play goes from 58 to 60 pictures a second and 14 ms of GPU in the first four minutes to 28 to 32 and 26 ms after the fourteenth, with as many draws. The phone's
heat margin goes from 0.28 to 0.68 and all cores end at 1.2 GHz: it slows itself down. The driver does not touch that protection; less work a picture is what it can do.
