# MC7 235 DARK (118.40.235)

Base: 234. The user: matches run very well in both games now (Sparking! ZERO nearly 60); left are hitches of Sparking! ZERO everywhere but the fight, FC 27's slow menus, its pale shadows on the pitch, and a blink when a
match is paused, left or over.

## FC 27: the menus' missing pipelines

The driver itself told the host to prepare 1024 pipelines at the start (P38, for phones short of memory). The list has grown to 1293 keys. The first 1024 were taken, 441 of them of no use in this mode, and the newest, those
of the menus and the last matches, **never, in any run**. In the 234 run 64 were made inside a picture: 4.5 s in all, 90 to 540 ms each. The limit is 4096 now. When memory runs short the host stops by itself.
The first start after the update makes more of them ahead and takes longer.

## Memory for the game's pools, every game (P176, P177)

A menu, a loading screen or a new scene makes pools of textures, and the host turns each into memory shared with the GPU, one after the other on the drawing thread. Sparking! ZERO, 234 run: 1024 of them, 4.2 ms each, up to 94
in one picture (60 to 390 ms). Of these 4.2 ms the memory itself is 1.9 and our own look at `/proc/self/maps` 0.65.
- **P176:** a thread keeps pairs of buffer and memory ready in the sizes that come again and again (4, 2, 1.5, 0.5 MiB; FC 27 also 8), made by the same calls with the same numbers. At most 48 MiB, none below 1200 MiB free, given
  back below 900. `MC7_POOL_STOCK=<MiB>`, 0 off. What they hold does not matter: the host writes the whole range first.
- **P177:** the look at the maps never refused a range in any log. After 64 that were right one in 32 is looked at; one refusal, and all are again.
Together about 60 % of that time, worked out from the parts, not measured on the phone.

## The blink when a match is left (P235 in the tests)

Half a second after the last scene P106 held the match's level whatever was shown (the log: 1.226 for fourteen pictures, 1.08 to 0.94 asked for); then the picture went from play's level and curve to the menu's at once.
Drawn again here on a software driver: the whole picture 8.7 of 255 darker from one picture to the next. Now a held level above 1 comes down slowly when clearly less is asked for, and the way from the match's look to
the menu's takes five pictures (at a cut it is all there at once, as before). The same test: at most 2.0. That this is the blink the user sees is likely, not proven.

## Darker shadows of players and goal on the pitch (P175)

The shadow takes the sun away and leaves the sky's light, about half of the picture's green. The pitch's own shaders (4 of the 567 dumped: the grass and the lines) know the shadow of players and goal apart from the stadium's.
Where the first is and the second is not, what the pitch gives before the haze is multiplied by 1 - k t (2 - t), k = 0.5. Lit, or in the stadium's shade, it is as it was, to the bit; so the match's light stays. The same in play,
scenes and replays. `MC7_FC_SHADOW_DARK=<0 to 90>`, 0 off. ARM's compiler: no cycle more (44.4 to 44.2, 22.1 as before). No later part of the chain finds anything else in the 567 shaders.

## Left as they are

- Sparking! ZERO's pictures of 370 to 690 ms with one busy thread of the game (its `RenderThread 0`), no GPU, upload or pipeline in them: nothing of the driver's to take away was found.
- FC 27's scenes and replays: the GPU is the limit (20 to 33 ms, up to 1319 draws). Nothing new with a gain that could be shown; the pipelines made ahead take away hitches there, not the load.

Look for in the log: `prewarm: ... pipeline keys` with nothing cut, `P175 shadows on the pitch: shader`, `P176 pools: N given at once`, `P177 placed maps`, and the host's `placed memory: N placements: allocation`.
