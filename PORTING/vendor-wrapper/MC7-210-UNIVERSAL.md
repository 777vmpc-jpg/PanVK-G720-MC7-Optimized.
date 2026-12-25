# 118.40.210: works on Peanuts Native 0.2.2 and everything after it

Base: 118.40.209. Resolution, light level, crowd and frame limit are untouched.

What happened: the 209 run was on the new Peanuts Native 0.2.3 (revision `cd676cc6d68d`). The driver knew hosts by their exact revision, did not know that one, and left out nearly all of its work for FC 27: the shader pack with the light, the light level, the GPU speed request, the processor and upload settings, the faster paths in the host's library. That is why neither the light nor the speed worked.

| Part | What changed | Off |
|---|---|---|
| Host version, `mc7_p1_host.h` | A revision that is none of the releases before 0.2.2 gets the profile of the newest version known. 0.2.0 and 0.2.1 keep their own, 0.1.x theirs; forks and builds without a revision get none. The log says which it was (`P25 host revision`) | `MC7_HOST_NEW=0` for revisions not named in the driver |
| P144, `mc7_p144_pack.h` | The game's shader library was looked for in the folder of one version. Now as the host does it: the one of the host's own version, else the newest with the same ABI. When its version changes, the changed copy is made again by itself | `MC7_FC_DUAL_ALL=0` |
| P108, P118 | The code they replace in the host's library is known for 0.2.3 too (`mem_any` is a function of its own there, `exec` has one command changed). They compare it word for word and leave a library they do not know alone, with a line in the log | `MC7_HOST_SCAN=0`, `MC7_HOST_WALK=0` |
| P141 | Taken out. The picture without the interface is bound in about 60 draws of a frame: in 3000 pictures of the 209 run not one was free to be left out | |
| P143 | Eight of the eleven modules arrived with the 209 run; only the three missing ones still go to the log | `MC7_FC_DUMP=0` |

0.2.3 against 0.2.2.1, from the published source: the same shader library version (`cbe3ef255d8a`) and ABI (`288a138fa7d1`), the same 59 commands with the same records, every environment switch the driver sets read as before, the same places that call Vulkan. The renderer moved from `dm/` to `engine/`.

What a later version can still change: a part of the driver that does not find what it knows stays out by itself and says so in the log. If the shader ABI changes, the light needs a new build.

Tested on the desk: the rule with the known revisions, 0.2.3, made-up ones, forks and things that are not revisions; all policy tests with 0.2.3 and a made-up version; the library finder with 13 kinds of library; and the replaced functions inside the real code of 0.2.2.1 and of 0.2.3 (built from source, run on an emulated ARM processor): the same answers and the same memory as before the change.
