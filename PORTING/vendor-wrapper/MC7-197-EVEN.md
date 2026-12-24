# 118.40.197-EVEN-ID9

From 196. Host: Peanuts Native 0.2.2.1. Resolution: as chosen in the app. Not tested on a device.

The 196 runs:

- **Sparking! ZERO**, fight: 50 to 54 fps while the phone is cool, 42 to 47 once the CPU is held at 1.5 GHz (195: 32 to 39). The replay thread is busy 98 % of the time then, 43 % of it in the walk over the command records. The change made for that in 196 did **not** start: `P118 exec: not in the library as known`. That function names 108 strings and tables, and they lie elsewhere in the published build.
- **FC 27**: the crowd's tables are read as they are now; recording 13 ms a frame (14.2), the match 47 to 51 fps, held by the GPU. A goal scene was much too bright: the game's own light has some cameras well above play (pitch 138 to 144 against 118 to 125).

Changes:

- P118: the walk is recognised by its instructions, registers, branches and jump table, with the numbers in instructions left open. If it is still another one, the log says which part.
- FC 27: shots brighter than play are held at its level (P106's measurement of the finished picture, 120 % instead of 73, the same for every kind of shot, no bend for the whites). Play and darker shots are not touched; 196's lighter dark tones stay. Simulated on the 195 recording: pitch 92 to 120 in every shot, 92 to 144 before.

Switches: `MC7_FC_EVEN` (40 to 160, 120 unless set, 0 off: the light of 196), `MC7_FC_SHADE`, `MC7_HOST_WALK=0`.
