# malisx2 0.7.0-pm2: experimental placed memory for G720

Base: bmdhacks/malisx2 `7ff78affed53397fa66ff4599735129cad2083b7`, matching
the supplied `malisx2-0.7.0-7ff78affed.zip`. Mesa remains at its upstream pin
`2b7d7b56958ec5d5eecf30ca49df443085645fd1`, without modifications.

The patch adds `VK_EXT_map_memory_placed` and `VK_KHR_map_memory2` on v12
(G620/G720) only when the kernel probe passes for both host-visible memory
types. `memoryMapPlaced` and `memoryUnmapReserve` are supported;
`memoryMapRangePlaced` is false: placed maps require the whole allocation.
Minimum placement alignment is 4096 bytes, matching the base driver's
supported kernel page size.

When either feature is enabled, native host-visible allocations use kbase
`FIXABLE` instead of `SAME_VA`. Mapping a CPU address never moves the GPU
address. Reserve-unmap replaces the CPU mapping with a PROT_NONE reservation,
leaving the GPU allocation alive. The probe checks retained contents and
queries committed pages at the original GPU address after unmapping. If any
step fails, the extension and features stay hidden. Non-opt-in applications
retain the original allocation policy. Existing dma-buf imports use their fd
for placed CPU mappings. No external-host-pointer import is added.

The patch follows the Vulkan placed-map/unmap contract and the public CSF
kbase allocation/mmap implementation. It does not contain decompiled code or
Arm binaries. Upstream malisx2's source-only rule is respected: this delivery
directory contains the patch, test and build recipe outside its source tree.

Validation before Android build: compiled the actual patched kbase files
with `-O2 -Wall -Wextra -Werror` and UBSan. Tests use a memfd-backed syscall
backend to exercise mapping/reservation, data retention, adjacent guard
pages, unchanged GPU address, rejected SAME_VA/unaligned/overflow/double maps,
and allocation/map/reserve/unmap/query failures. These are CPU/kernel-interface
tests, not Mali GPU execution tests. The Android build retains libpoly
geometry/tessellation support and all architectures in the base driver.

pm2: pm1's probe failed on an MT6899 phone (G720 MC7, Android 17): the
readiness report showed neither extension and no reason. A failed probe now
says which step failed (FIXABLE allocation, CPU map at the GPU VA,
reserve-unmap, MEM_QUERY, remap or data check) with its errno, in the log
line and at the end of driverInfo (`pm-probe-fail(...)`), which the readiness
report prints as `driver.info`.

Device test: import the experimental ZIP into Peanuts Native 0.2.0 and select
it explicitly. Look for `malisx2 placed memory: kernel probe passed` and the
host's placed-map report. If startup or rendering fails, retain the complete
log: upstream targets ARMSX2 and adding this memory extension does not establish
full Peanuts compatibility. Test FC27, Dragon Ball Sparking! ZERO and Hogwarts
at the same 1x settings; no FPS or stability gain is claimed without device data.
