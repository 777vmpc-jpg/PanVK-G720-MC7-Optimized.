# MC7 217: FC 27's exposure without its delay (P156), generated pictures in cutscenes and replays (P157)

Not run on a device yet. What is measured here and what is worked out is said for each.

## P156: the light, where it is made

FC 27 measures each picture on the GPU, reads the result back two or three pictures later and lets its exposure follow. A device's own log of 680 pictures in a row (174) holds
both numbers. After a cut up to three pictures are drawn with the exposure of the shot before (up to eleven times too bright), and it takes six to ten pictures out of the dark.
Inside a shot the exposure jumped by a tenth or more (natural log) 148 times, by a third or more 48 times, by 2.42 at most.

All corrections since 184 worked on the finished picture, where what was too bright is already gone. This one works on the light before it becomes a picture:

- `test_p97/tile.comp` leaves the exposure the frame was drawn with, `mean.comp` (`-DEYE`) decides in the same frame what it should have been: at a cut at once what the game is
  going to settle at, inside a shot a slow walk after it (5 % a picture at most, 2 to 3 % later on), other cameras a third nearer to play's once play has been seen (all of it only
  up to a factor of about three; a bright or dark place stays one);
- the six pixel shaders that turn light into the picture multiply by the ratio. They are known by their shape, not by a hash.

What the game measures is the scene's own light, so it never sees the change. In play the game's own exposure is what it ends at: the look of 214 stays.

| the device's 680 pictures, worked out | the game | shown |
|---|---|---|
| exposure jumps over 0.1 inside a shot | 141 to 148, by how cuts are told | 0 |
| over 0.3 | 44 to 48 | 0 |
| largest | 2.42 | 0.05 |

`test_p156_run.c` plays 1105 pictures, 17 shots (white screens, menus, line-up, play, replays by day and night) through the real shaders on a software GPU with a model of the
game's delay: 52 jumps in the game's, none shown; the first picture of a shot within 0.20 of where the shot ends; play within 0.062 of the game's own.

Recognition: exactly the 6 right ones of the 567 modules of the 216 dump. Cost by ARM's compiler: a tenth of a cycle a pixel and one uniform load, worked out at 0.05 ms or so.
The library of pipelines is made again once (`P95_MAGIC`). `MC7_FC_EYE=0` turns it off. Log: `P156 exposure`.

## P157: one picture between two of the game's, in cutscenes and replays

At 1080p the GPU itself needs 25 to 35 ms for a cutscene's picture. Nothing that is left to take off a shader makes 16 of that. Peanuts Native has a generator of its own (ZeroFG),
off by default and only for the whole game. `mc7_p157_scene_frames.h` calls the functions its panel calls (`nxhost_framegen_*`, by name from the library's symbol table):

- cutscenes, replays, close shots: one generated picture after each of the game's, from about the third picture of the shot on;
- play and menus at 40 a second or more: none. A scene that stays under 38 gets them until it has picked up again;
- made once, in the first menu with a 3D scene (a wait of some 200 ms, 60 to 80 MB of memory).

The rule and the app's own pacer together, worked out, for a generated picture that costs 7 ms: a cutscene of 28 ms shows 56 a second (28 of them the game's), one of 38 ms 44,
play stays as it was. For 4 ms: 62 and 47; for 10 ms: 52 and 41. **What it costs on the phone nobody has measured.** The game itself does not get faster by this: it gets 2 to 5
pictures a second slower in those shots. Text over a replay can show a slight edge, and a wipe one smeared picture.

Frame generation that is on in the app is left as it is; switching it on and off again there ends this for the run. `MC7_FC_GEN=0` turns it off. An app without the functions, or
whose generator does not start: nothing changes. Log: `P157`.
