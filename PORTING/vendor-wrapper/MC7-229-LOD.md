# MC7 229 LOD (118.40.229)

Asked: look on the web for a way to raise the fps of FC 27's scenes.

| Part | What | Switch |
|---|---|---|
| P169, `mc7_p169_detail.h` | Frostbite's own `MeshSettings.GlobalLodScale` at 70 % of the game's value: meshes give way to their coarser ones sooner | `MC7_FC_LOD=30..100`, 100 leaves the game alone |

**Not measured.** Two things are only known once it has run on the phone: whether FC 27 has the class under this name (Venice Unleashed documents `MeshSettings.globalLodScale` for an older Frostbite), and whether its players and crowd follow it. If not found, nothing changes and the log says why.

How it is found: as Peanuts finds `SimulationTimeSettings` (engine/host/hle_fpslock.c, GPL-3.0): class and field by name, no fixed address. Written only if the field's type is that of a known float, the object says it is of that class and the value is sensible. All through `process_vm_readv/writev`, so a page that went away is an error and not a crash.

Scenes have 2.6 to 2.8 million vertices a frame against 1.0 to 1.1 in play, about 2.8 ms of GPU a million (a regression over two profiles, not proof). It applies in play as well.

In the log: `P169 detail of the meshes: ...`, and once, a minute in, `P169 has <class>: <field>=<value>` for the engine's settings about detail, shadows and quality (at most 40 lines). This is the map for the next step.

Not taken: the community's FPSLocker patch for this very version (731AE9FEAA0C8856) moves the dynamic resolution's target from 33.3 ms. That would lower the resolution in scenes, which the user does not want.
