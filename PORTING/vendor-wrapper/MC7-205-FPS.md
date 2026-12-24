# 118.40.205: 204's memory part out, no measuring in a fight, a clock floor that has to prove itself

Base: 118.40.204. Host: Peanuts Native 0.2.2.1. Resolution, light and frame limit are untouched.

Measured in the 204 run (same device). What went wrong in FC 27: P134 made the swap churn (17,000 to 43,000 major faults a second, 1,000 to 3,000 in the builds before;
process memory 3041 MB, 2335 to 2625 before; a match 28.2 pictures a second, 44.5 in 203), and P135 let images go that the GPU had drawn and that come back empty, up to
240 MB at a time. What went right: P133 took Sparking! ZERO from 21.93 to 21.56 ms of GPU a frame.

| Part | Game | What changes | Switch |
|---|---|---|---|
| P134, P135 | both, FC 27 | Taken out: memory and images as in 203 | - |
| P115, P116, P117 | Sparking! ZERO | The samples, the frame timed draw by draw and the 10 s trials no longer run by themselves | `MC7_SAMPLE=1`, `MC7_TRY=1` |
| P121 | both | Trials in turns of 16 frames, one after the other; each keeps the way that was better | `MC7_GPU_CLOCK=0` |
| P136 | both | A floor under the clock of the two recording threads, only if pictures come 1.5 % faster with it, never while the phone is hot | `MC7_SCHED_FLOOR=0` / `1` |
| P137 | both | One log line: who holds the process's memory, a minute into a match or fight | `MC7_RAM_LOG=0` |

Log lines to read: `P136 clock floor`, `P121 measured in turns`, `P137 memory of the process`, `P133 parts`.
