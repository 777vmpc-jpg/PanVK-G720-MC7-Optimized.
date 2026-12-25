# MC7 216: FC 27's vertex shaders ask each question once (P155), one crowd table, one blink of light

From the 215 run and its dump of all shaders (269 vertex, 298 pixel). Light, colours and resolution are otherwise 214's.

## P155: one if for each question

The console's instructions carry a condition each; the host writes every one of them as an `if` of its own. A shader that asks "has this player a second bone?" once holds that
question fifty times, and the compiler keeps every value alive across all of them, in memory once the registers are full.

`mc7_p155_one_if.h` reads such a shader as a graph, finds the conditions that another one decides, and writes it again with one if/else for each large question, both sides made for
their own case. Only FC 27's vertex shaders with 40 ifs or more that read storage buffers and have no loops and no writes; whatever is not understood stays as it came. No read is
done that the original would not do in the same case: this game reads outside its buffers, and its uniform buffers have no guard.

ARM's offline compiler 8.6.0 for Mali-G720, 168 of the 181 shaders that change:

| | before | after |
|---|---|---|
| longest path, cycles, sum | 6873 | 5518 |
| arithmetic, sum | 845 | 701 |
| bytes kept in memory for want of registers, sum | 5494 | 140 |
| the three heaviest, longest path | 80, 82, 78 | 55, 45, 39 |

One shader, `fc117fbb45dee924`, comes out about 8 % worse. Rewriting takes about 2 ms a shader on a PC, 11 at most, once.

`MC7_FC_ONE_IF=0` turns it off.

P154 does less than in 215: its rows only, and in compute shaders only where 60 accesses or more stand in rows (the two that move players by their bones).

Pixel shaders: P138 and P140 had already taken the larger part (sum of the bounds 17549 to 8140 cycles on this dump). What is left is the game's own loops over its lights.

## The crowd

The game keeps its crowd in two 16384x16 tables. The second one, made 67 ms before the first, was given the first one's memory as a guess, and with six uploads in five minutes
that guess was never checked: it showed the other table's contents. Memory that a living image has proved its own is no longer offered to an image older than the owner's last upload,
and an image without its own is searched for again after a second. The log proves the wrong tie; that it is the very glitch that was seen is likely, not proved.

## The light

After a camera cut the game's own exposure still moves for two to four pictures. The level met the first one and came down by halves behind the others (1.087, 1.000, 0.953): a short
blink. When the picture is the last one, lighter all over (six parts in the same proportions), the level now goes with it in that same picture. Within eight pictures of a cut
it goes up with it too. Dissolves, wipes and fades are as before.

## Tests

- `test_p155.c`, `test_p155.vert`: an interpreter runs both versions on made-up numbers: outputs the same to the bit, no read that the original does not do; damaged modules are never
  read outside.
- Offline only (the game's shaders are never in the repository): 181 shaders, 1500 runs each, no difference.
- `test_tbuf_twins.c`, modes `l` and `r`: a second table that is seldom uploaded gets its own memory.
- `test_p103_lvp.c`, `settles()`: after a cut, at most 0.02 over what each picture asks for (0.186 before).

Not tested on a device. The first match after the update compiles these shaders again and may stutter once.
