# P96 NC3-L1 / Mali-G720 MC7 / ID9
Base: NC3-L1 ce18634c35fc96c7e70ff81003c67636c919b6ab, through P86 and P95. STANDS shader filters are not merged. The P86 BCn implementation and M9B-3 global dependency are retained.
 
## Driver changes
- P95 mapped-memory flush/invalidate interval union, compact BCn scratch allocation.
- P96 exact duplicate global-memory barrier entries eliminated within one legacy call; stage/access masks, buffer/image dependencies and call boundaries preserved. No claim of M8B's host lookahead.
- P96 contiguous buffer-to-buffer copies coalesced within one valid call, source/destination offsets preserved. No cross-call reorder.
- P96 NC22 exact-layout descriptor pool reuse, pressure-sensitive warm retention (4/2/1 pools after native reset); no reuse of failed reset pools.
- Runtime log counters distinguish interval, barrier and copy-region reductions from actual transferred bytes. No fixed FPS or fabricated capabilities.
- No changes to render scale, texture output format policy, driver ID or app package; single driver ZIP.

## Remaining host-only functions
M3/M5 shadow guest memory and NVN sparse virtual pool resolution, GPU authority, M6G HOST_CACHED selection/flush discipline, M8B dirty-page/chunk and row writeback, submission-scoped UBO/SSBO address cache, M9B-4 BC alias, M9C-D++ ASTC demotion, M11C/H2A/H2B and IC-G19 cross-stage shader rewriting require NVN/host metadata or a distinct fully validated Vulkan implementation. They are not completed by this HAL update. The existing complete source audit exports the original reference source and full patch independently of the driver; it is not linked into the HAL. Do not force these switches on stock Native or advertise unsupported Vulkan features. Optional FG/SR and ASTC should not be forced. G925 measured reductions are not G720 results.
 
## Validation
CI runs regression tests plus original P86 compile/validation pipeline. Physical G720 validation remains required.
