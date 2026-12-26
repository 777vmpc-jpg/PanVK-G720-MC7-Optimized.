# MC7 233 CORE (118.40.233)

Base: 232. The user turned on the app's "Use fast cores", thought it better, and asked for it inside the driver, improved, so that the switch can stay off.

**What the switch does** (host 0.2.3, `nxlaunch.c` pinThreads): every 5 s `vk-replay` is locked to the one fastest core (cpu 7), `vk-enc` and the game's threads (named `0x...`) to the other three
fast ones. Nothing keeps the rest of the process off cpu 7, and `vk-replay` cannot leave it. The 231 run had it on ("thread placement" at the start, 26 light threads for P114 instead of 54):

| waiting for a core, ms a frame (median) | switch on | off, runs since 24 December |
|---|---|---|
| slow windows with an idle GPU (slides, loading) | 10.2 (2 windows) | 1.6 (98) |
| GPU 20 ms and more (scenes, replays) | 5.5 (4) | 1.5 (1200) |

Few windows with it on, one run. In play there is no difference (0.9 against 0.8 to 1.3).

**P174** (`mc7_p174_own_core.h`): the other way round. Every other thread of the process leaves the fastest core, `vk-replay` keeps all four. The game then has three, so this is measured on the phone:
5 s without, 10 with, 5 without; the time `vk-replay` and the game's busiest thread stood ready without a core must fall by a twelfth. Asked again after 60, 120, 240 s. All games. `MC7_OWN_CORE=0` off.
Why waiting matters: in 25 runs one ms more a frame of it goes with 0.9 ms more of an idle GPU (FC scenes 0.73 to 1.07, Sparking! ZERO 0.64 to 1.47; `vk-enc`'s waiting shows no such link).

It stands aside while the app's switch is on (a line says so). When the app gives the two threads every core back after another app's window was in front, they return to the fast ones; before, they stayed on
all eight. P172 and P165 go back to the cores the thread had at that moment, not to those of the start.

Here, on four equal cores with threads like the game's: the two together wait 21 to 28 % less in three loads; `vk-replay` alone 0.30 to 0.17 of its work, the main thread 0.25 to 0.33.
**On the phone not measured.** At 1.5 ms of waiting a frame of 30 the most to be had in scenes is some 3 %; more only where the waiting is long (slides, hot replays).

Look for in the log: `P174 vk-replay and the game's busiest thread stood ready`, `P172 vk-replay without a core`, `P173 picture`.

**Sparking! ZERO's shaders.** Not public: the game has them inside its encrypted packages (peanuts-native issue 92, nxnative issue 714), and the names in our logs belong to the host's translation.
