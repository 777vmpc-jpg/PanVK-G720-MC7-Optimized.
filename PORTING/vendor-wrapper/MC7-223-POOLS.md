# MC7 223 POOLS (118.40.223)

Made from the 221 run of DRAGON BALL Sparking! ZERO (25 December, 19:32, 22 minutes, Peanuts Native 0.2.3). FC 27 is as in 222.

## What the run shows

* The phone was hot from the first minute (thermal headroom 0.66, fast cores at 1.0 to 1.5 GHz). Fights ran at about 40 pictures a second in the first two minutes,
  27 to 35 after that, and 18 to 25 from minute 13, where the GPU's time for the same number of draws went from 23 to 40 and more ms. That last part is the phone
  protecting itself; the driver does not touch it.
* At 17.5 minutes the app's frame generation was turned on. From then on the app itself reports "display backpressure", a picture waits 30 to 50 ms for the display, and
  with 26 ms of GPU time only 23 pictures a second come out.

## P164: the shader pools stay in memory

On a phone under 9 GiB of RAM the host moves every pool with shader code into a file, so that the system can drop its pages. The game made 1451 such pools, 660 of them in
the first minute. Each was copied to the file when it was made (22 logged samples: 8 ms on average, on the game's thread, so about 11 s in all), then the GPU needed nearly
every one, which copied it back out of the file. 4 MiB were left in the file at the end. For Sparking! ZERO `DM_MEM_FILEBACK=0` now.

* `MC7_DB_FILEBACK_KINDS=shader`: as before.
* With little free memory and the launcher's RAM saver on, its big texture pools still go to the file.
* The pictures' data does not go through this; how a pool in plain memory is given to
  the GPU is known from FC 27 on the same phone and host: 255 such pools in the run of 19:08, none refused.

## P165: the command thread finds a free core

`vk-enc` hands a frame's commands to the driver, on the four fast cores (P113). In this run it worked 6 to 7 ms a frame and waited another 7 to 8 for a core, and the
recording waited 5 to 7 ms a frame for it; on the cool phone the day before the wait was 2.5 ms. While the thread waits nine tenths of its work or more, the driver tries
the fast cores and all of them in turns of 5 s and keeps all of them for three minutes if the time from ready to done is a tenth less. Otherwise everything stays as it was.
`MC7_ENC_CORES=0` turns it off. In every game on 0.2.2 and newer.

## Not solved here

* Pictures of 150 to 200 ms with thousands of page reads: memory the system had compressed or dropped and reads back. They have no pool move in them.
* The GPU's time in fights. The clean-up of 222 (P163) was tried on the 20 shaders of this game at hand: at most 5 % in one of them, so it is not used here.

## Read in the next log

`P92 DB: ... fileback=none (P164`, no line "file-backed pools", `P165 vk-enc waited for a core`, and "encoder on a core ..., waited for a core ..." in the pace cost lines.

Tested here only, not on the phone: `test_db_defaults.c`, `test_p165_enc_cores.c`.
