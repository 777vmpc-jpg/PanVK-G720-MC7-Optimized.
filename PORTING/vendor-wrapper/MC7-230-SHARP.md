# MC7 230 SHARP (118.40.230)

FC 27. Base: 228 (229's P169, the engine's mesh setting, is taken out: no gain seen).

**P170, `mc7_p170_dof.h`: scenes and replays without the depth of field's blur.** In all 17 scene pictures profiled so far and in none of the 45 of play, the game
halves the finished light picture (960x540), blurs it across and down with five points each and blends it over the sharp one. The blur does not know what stands in
front: soft rims around every player, heads smeared into the sky. The blend is left out, and with it the two blurs and the smaller copy. What stays is the picture under
it, the game's own, at the size the user chose. Known by what the shaders contain and by the pipeline's blend; anything else is drawn as the game asks.
`MC7_FC_DOF=1`: as the game has it. Costs in the profiles: about 1 ms of a scene's 25 to 30.

**P106: the level just after a cut.** Where the first pictures of a shot change in what they show, the level came down by halves (229 run: 0.99, 0.94, 0.92, 0.91 where
0.855 was asked for). Within four pictures of a cut it now comes down at once; not in a dissolve or a wipe. What it comes down to is unchanged.

Read in the next display log: `P170 FC depth of field ...: its last draw left out (blend 1, factors 6 7`, `P170 FC scenes and replays sharp: N pictures`, and
`P106 too light inside a shot` with 1 to 4 pictures after the cut (17 lines in all in the 229 run).
