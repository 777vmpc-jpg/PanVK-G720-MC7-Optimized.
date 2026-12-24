# 118.40.196-HOST-ID9

From 195. Host: Peanuts Native 0.2.2.1. Resolution: as chosen in the app. Not tested on a device.

What the 195 run showed (samples of the host's replay thread, P115):

- **Sparking! ZERO**, fight, 25 to 28 ms a frame on `vk-replay`: 24.6 % in one question asked twice for each draw ("is any texel buffer store not done yet", a walk over the whole index each time) and about 33 % waiting for command records in memory the CPU does not cache.
- **FC 27**: 28 % of that thread reading the crowd's tables through `process_vm_readv`. The kernel cannot pin the pages of a Mali allocation and answers EFAULT; the host takes that for "not mapped" and uploads **zeros**. 12 % more in the hash of texture edges, 8 uncached bytes at a time.
- The window copy on its own queue (P117) was slower on the device: 25.2 ms between frames, 22.3 as the host does it.

Changes:

- **P118** (`mc7_p118_host_paths.h`): reads of placed memory answered with the memory's content (FC 27 and Sparking! ZERO), the "yes" of the repeated question kept until a submission finishes, the command records read 1 KiB at a time into cached memory (both Sparking! ZERO only), the edge hash 64 bytes at a time (same values). Each function of the host is recognised by its whole machine code; another host build is left alone.
- **P119** (`mc7_p119_shade.h`): FC 27's dark tones a little lighter in the host's last draw, by the pixel alone (grey 10 becomes 15, 80 becomes 96, 118 becomes 129, 200 becomes 201, white stays). Nothing is measured, so nothing can flicker with it.
- **P117** off unless `MC7_PRESENT_QUEUE=1`.

Switches: `MC7_HOST_READ=0`, `MC7_HOST_PENDING=0`, `MC7_HOST_WALK=0`, `MC7_HOST_HASH=0`, `MC7_FC_SHADE=0` (or 1 to 100; 60 unless set).

In the display log: `P118 ...` lines at the start (what was replaced) and every 30 s (reads, questions, records), `P119 FC light`.
