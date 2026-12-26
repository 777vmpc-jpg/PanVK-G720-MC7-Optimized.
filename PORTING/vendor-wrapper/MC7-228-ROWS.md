# MC7 228 ROWS (118.40.228)

Asked: take away what holds the GPU back in FC 27's scenes and replays.

| Part | What | Switch |
|---|---|---|
| P168, `mc7_p168_pixel_rows.h` | The big pixel shaders (4000 words or more) read lights, shadows and the crowd's people in rows of up to four numbers | `MC7_FC_ROWS=0` as before |

The 227's crowd colours (P167) stay.

## Why

In the profiles most of a scene's GPU time is the main pass, and its big pixel shaders wait for the memory unit, not for arithmetic. A read costs one cycle there, be it of one number or of four. Every light is about forty numbers, read one by one for every pixel.

Counted with ARM's offline compiler for Mali-G720, over the 298 pixel shaders of the dump, as they are after P163:

| | before | after |
|---|---|---|
| all, cycles of the memory unit | 6468 | 4828 |
| `4b43f3012bff8de9`, 5.7 % of a scene | 104 | 69 |
| `b430be65e675fe4e`, 3.1 % | 81 | 46 |
| `25847b9f4e6e7779`, 7.1 % | 12 | 4 |
| `8d81d5aaa575e66b`, 8.9 % | 66 | 61 |

Weighed with the times measured on the phone in two runs, about 8 % of what scenes cost above the floor, with 37 % of that cost in shaders whose names are not matched and which are counted as no gain. **This is a count, not a measurement.**

## Checked here

* The same places are read: 170 shaders of the dump, 109 872 addresses worked out before and after, none wrong, and no other instruction changed (`check_p168.py`). A row put one number off on purpose is found.
* 120 of them drawn on a software driver: 11.4 million values, none different. That test alone does not enter the light loops, hence the one above.
* Whatever recognises a shader later (FC169, the NaN hold, dual source, NonUniform) finds the same as before.

The changed shaders are compiled once more in the first match, so that one can stutter more than the next.

In the log: `P168 lights and shadows of FC's pixel shaders: read in rows` and `P168 rows: N pixel shaders`.
