# MC7 231 PITCH (118.40.231)

FC 27. Base: 230. The user sees another pitch in scenes and replays than in play. Measured in the videos of the 230 run with the driver's own rule (`level.vert`), taking the
driver's light back out (checked against the log: play 0.154 to 0.165 of light at level 1.00; the log has 0.162 at 1.00):

- the game itself gives the same pitch of one match between 0.06 (behind the goal) and 0.33 (at the corner) of light, blue at 0.31 to 0.48 of green, red at 0.71 to 0.87;
- the driver brought the light together, but a tenth too dark in every scene and replay: `MC7_FC_SCENE`=90, meant for shirts, faces and the sun on them (221), also held the pitch
  back; and a fifth of each camera's own difference stayed (`VIEW`);
- the colour was not touched: olive behind the goal, cold green in a celebration in the shade.

**P171.** The compute shader that measures the picture learns, in play, the red and blue the pitch of this match is shown with (as P153 does for its light; a menu forgets it).
In scenes and replays the pitch now has play's light (`SCENE` no longer counts for it, `VIEW` 0.08) and its red and blue are taken 85 % of the way to play's, within 0.75 to 1.25:
at once at a cut (also at one the six parts do not tell, by the jump of the colour itself), inside a shot at most 0.01 a picture. No fixed colour: another match, hour or stadium has
its own. Before play was seen (the scenes before kick-off) the pitch keeps the game's colour. Players, stands, sky and boards: computed as before, to the bit in the test.
`MC7_FC_SAME`=0 to 100, 100 unless set; 0 as in 230.

By C and lavapipe (`one_pitch` in `test_p103_lvp.c`), nine cameras as the videos have them, over play's: light 0.89-1.02 -> 0.95-1.03, red 0.86-1.02 -> 0.97-1.01, blue 0.84-1.22 -> 0.96-1.03.
Cost by ARM's compiler: 0.07 cycles a pixel in the last draw (about 0.03 ms).

What it does not do: shade and sun inside one picture stay; green boards near the pitch are counted a little (a low camera in front of them), as before.

Log: `P171 the pitch of a match made play's in them, 100 %`, and at each `P106 level held`: `P171 its red .. and blue .. of green in play, now taken by .. and ..`.
