# MC7 237 STOCK (118.40.237)

Base: 236. One fault of its P178 put right.

## The fault (mine), measured on the phone

236's `mc7-images` thread, its stock full, destroyed an image nobody asked for to make room, then at once made the same one again, and so on without end: Sparking! ZERO made 184,213 images in 53 s for some 5,000
requests; FC 27 123,819 for 6,000. FC 27's play went from 55-60 to 25-43 fps against 235 (GPU 13.5 -> 18.5 ms, replay recording 12 -> 20 ms, pictures of 100 ms or more 25 -> 76). That the thread is the whole cause of
the FC drop is likely, not proven.

## The fix

- a place given up is not filled again until that image is asked for again;
- the thread never makes more than the stock plus two for each request, whatever else goes wrong.
The test `test_p178_image_stock.c` has the case: 236's code makes over 200,000 images in it, this one at most the number above.

## What P178 did where it worked

Sparking! ZERO, new images: 0.70 -> 0.44 ms each (235 -> 236), 0.64 -> 0.35 in pictures with 50 or more, with the thread going round all the while. FC 27's first 236 run had no list yet: 0.73 -> 0.86 over all.

## Not explained

In the 236 run of Sparking! ZERO a rectangle of small black shapes over part of a picture (the user's photos). Whether 236 brought it is not known: nothing in the log. `MC7_IMAGE_STOCK=0` turns P178 off; the same scene
with and without says whether it is P178's.

Sparking! ZERO's fight on the large stage is GPU-bound (35-45 ms) in 235 and 236 alike. It needs a run with `DM_VK_GPUPROF=300` and `DM_VK_GPUPROF_LIST=1`.
