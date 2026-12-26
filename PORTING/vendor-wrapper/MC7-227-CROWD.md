# MC7 227 CROWD (118.40.227)

Seen in the 226 run (21:22): the crowd in random colours, lime, pink and blue.

| Part | What | Switch |
|---|---|---|
| P167, `mc7_tbuf_mirror.h` (`CROWD227-four.patch`) | The crowd's tables of 4-byte texels, the colours of people and cards, are drawn from the host's own bytes and no longer looked for in guest memory | `MC7_TM_FOUR=1` as before |

## Why

The crowd is drawn from tables. The driver follows those the GPU writes and refreshes them. In the 226 run it also followed the 16384x16 table of 4-byte texels, whose bytes it had found, twice, at a place in memory.

* In 59 logged runs since 173, that table was followed in this one alone, and this is the one with the wrong colours.
* In the 17:37 run of 219, same stadium and opening, the same table was uploaded 897 times without being followed, and the cards made the right picture.
* It depends on where the game's data lies in memory, so any earlier version could have shown it. It does not come from the return to the normal standard.

## Checked here

`test_tbuf_four.c` shows the fault (a copy of the colours near the GPU's writes is taken for the table) and that it is gone. The tables of 8 and 16 bytes are followed as before.

No frame rate gain is claimed: a few searches fewer, nothing measured.

In the log: `P167 FC crowd's colour tables: the host's own bytes` and `P167 crowd: image 16384x16 (4-byte texels, ...) is the host's own`.
