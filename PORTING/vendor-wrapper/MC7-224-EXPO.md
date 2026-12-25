# MC7 224 EXPO (118.40.224)

Made from the 223 run of FC 27 (25 December, 20:25, 7.5 minutes): "some pictures, scenes and replays are not right, the light, the colour".

## A defect of 222 and 223, repaired

P163 (222) takes work nobody needs out of the game's pixel shaders. It also rewrote the three small ones that work out the game's exposure. `mc7_fc169_half.h` keeps what
those write inside the range of a 16-bit float, and knows them by their exact words; after P163 it no longer did. A value past the range becomes infinite in a table the
game carries from one picture to the next. The three log lines "FC169 half exposure guard" are in both runs of 221 and missing in 223.

The run agrees with that: the measured light jumped by up to 7.2 inside a shot (at most 3.0 in 221), and for 50 seconds of play the pitch was 38 % lighter with the same
measured light, until the picture was set up again. It is no proof that every wrong picture came from there; there is no photograph of one.

Now P163 leaves every shader under 4000 words as it is. Those were 8 of 178 and 2 of 2254 cycles saved, so the gain stays.

## Checked here

* The 567 shaders of a dump of this game, through everything that looks at a shader after P163: only these three had lost something.
* 171 of the changed shaders drawn before and after with extreme inputs (0, 1e12, 1e-7 among them): 16.1 million values, none different.
* Not tested on the phone.

## In that run, set in the app's own panel

Portable mode (1280x720) from 1:40 to 5:04, and a cap of 30 pictures a second from 4:12 to about 7:15. The driver does not touch either.

Sparking! ZERO: as in 223 (`MC7-223-POOLS.md`).
