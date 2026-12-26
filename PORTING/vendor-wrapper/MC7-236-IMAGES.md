# MC7 236 IMAGES (118.40.236)

Base: 235, everything of it kept. One new part, for every game on Peanuts 0.2.2 and later.

## What the first runs of 235 showed (measured on the phone)

- FC 27: pipelines made inside long pictures 103 (6.8 s) -> 0; pictures of 100 ms or more 75 (30.0 s) -> 24 (4.9 s); placing of pool memory 2814 -> 916 ms.
- Sparking! ZERO: 1024 of 1184 pools given at once, 4.3 -> 2.3 ms each; pictures of 100 ms or more 45 (10.3 s) -> 52 (12.3 s): **not better as a whole**. In 19 stalls read with the host's `DM_HITCH_DUMP` the
  drawing thread mostly waits while the game's own thread loads a level or clears its memory. That is the game's code.
- Its fight ran at 20 to 32 fps (GPU 28 to 48 ms; the 234 run 45 to 58). Another, heavier stage (its ground is a virtual texture; 28 to 42 fps in 190 to 195 too) and a chain of particle shaders seen in none of 17 earlier runs.
  Menus' GPU times are inside the range of those runs. What costs the time there is not known: it needs a run with `DM_VK_GPUPROF=300` and `DM_VK_GPUPROF_LIST=1` (`MC7_GPU_PROF` reaches only host 0.1.11).
- The app's "Instanced draws" joined nothing in either game.

## Images made ahead (P178, `mc7_p178_image_stock.h`)

New images cost 0.65 to 0.73 ms each on the drawing thread in both games and all builds: 325 in one picture, 289 ms. Of that `vkCreateImage` inside ARM's driver is 0.17 to 0.40 ms (old timings, more than fifty runs).
An image without memory is only its description, so a thread (`mc7-images`) keeps some ready of the descriptions the game asks for:
- a request that is the same in every field (flags, size, format, mips, layers, usage, list of formats, compression) gets one; whatever cannot be repeated exactly goes the old way;
- how many of each: the most asked for within two seconds, 128 at most, 1024 in all; none are made with less than 600 MiB free. They hold no memory of pictures, only ARM's bookkeeping;
- the list is kept for each game in the driver's private cache folder (`mc7-images`, checksum, replaced as a whole), so from the second start on the first menu finds its images. A kind asked for less is halved each run, one not
  asked for is dropped after eight;
- the game's thread never waits for the helper: if the lock is not free after a few tries, the request goes the old way.
`MC7_IMAGE_STOCK=<images>`, 0 off.

**Worked out, not measured on the phone:** 0.2 to 0.3 ms less for each image given at once, about a third of what new images cost (some 90 ms of a picture with 325). It takes nothing from the GPU's time and nothing from the game's own
loading. The first start of a game only learns; the second is the one to judge.

Tested here: threads, device taken away in between, damaged files, refused formats, low memory (address, undefined and thread sanitizers); and the driver's texture path on a software driver: all bytes the same with the images made ahead,
60 of 60 given at once in the second run.

Look for in the log: `P178 images made before they are asked for: ... kinds known from before` and, every 1024 images, `P178 images: N given at once, M made when asked for (us each)`.
