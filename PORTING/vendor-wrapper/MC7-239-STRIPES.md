# MC7 239 STRIPES (118.40.239)

Base: 238. Two things that were on are now off unless asked: P131 (`MC7_DB_GATHER=1`, the rewrite of Sparking! ZERO's temporal filter) and P176 (`MC7_POOL_STOCK=48`, pool memory made ahead, every game).

The user: black stripes and a checkered grid over the background in the World Tournament arena. With `MC7_DB_GATHER=0` and `MC7_POOL_STOCK=0` in 238 the stripes were gone (one run on the phone, same driver). This build
is that configuration, with nothing to type. Which of the two made the stripes is not known: the user will not run another test. P131 matched the game's own module bit for bit on a software device.

Given up with it: P131's time on the phone in 203 (4.42 -> 1.74 ms a run of the pass) and P176's pool memory ready before it is asked for.

Not solved here: the arena's crowd still blinking (the user, with both off), and the frame rate in that arena (GPU 34 to 43 ms a frame). Every run with 47 to 50 fps was in an arena without a crowd. Fixed full-screen passes
took about 1.4 times as long in the 238 run as in the 204 run, so the phone itself was slower in that session.
