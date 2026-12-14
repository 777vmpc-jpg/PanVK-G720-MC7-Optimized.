# MC7 Regression Laboratory
Reference: Alternative 0.2.1 R3 Recovery (52e9e5f3d5e9519fa0571bc13ced188f7e2ed3d3). This commit changes no driver source. The hosted workflow runs the same deterministic shader, host-policy, FIFO and Vulkan framebuffer assertions on the reference and candidate. Existing full ARM64 build still tests ASTC/BCn, buffer mirrors, cache, and the rest; no synthetic result establishes game FPS or lighting correctness. No game assets or user logs committed.

## Local log analysis
python3 lab/analyze.py --selftest
python3 lab/analyze.py --host host.zip --driver driver.txt --output baseline.json
python3 lab/analyze.py --host candidate.zip --driver candidate.txt --baseline baseline.json
Use --matched only after manually confirming same device, game pack, engine revision, scene, resolution, settings, thermal conditions and cache state. A matched comparison with sufficient telemetry flags >10% median-window FPS regression, new crash/device-lost reports, increasing conversion errors, or loss of ASTC telemetry with decoded BC uploads. Unmatched observations never certify a pass. No inference of full-session average/1% low from sampled windows; major faults and uploads are cumulative sampled counters, not normalized by duration. Missing fields are null. Do not publish raw logs. For private controlled tests, preserve pipeline caches and compare identical scenes.

## Offline compiler (optional; NOT provisioned)
Install the official Arm Performance Studio Mali Offline Compiler with Mali-G720 support on an authorized Linux machine. Run bash lab/smoke.sh . results and bash lab/mali.sh results. It emits compiler JSON for original and transformed fixture modules; compare register/spill and estimated ALU/texture/load-store/varying cost under the same compiler version. No cycle-to-FPS conversion. The hosted runner has no installer/license or configured self-hosted worker; missing tool is BLOCKED, not PASS. Official: https://developer.arm.com/Tools%20and%20Software/Mali%20Offline%20Compiler

## TC2 FVP (blocked)
Reference platform docs: https://totalcompute.docs.arm.com/en/tc2-2023.10.04/totalcompute/tc2/user-guide.html
Requires provisioned FVP binary, compatible Android reference image, Mali GPU rendering mode, DDK/prebuilt binaries and permitted license/access. A TC2 reference design is not the MT6899 / HyperOS 4 phone, and does not supply its vendor HAL. Before calling any FVP test Mali, verify Vulkan physical device name and driver, not SwiftShader. No FVP boot, Android installation, game execution or remote device access occurred. Do not transfer user credentials or proprietary binaries into public CI. Actual bridge/game validation requires suitable licensed vendor environment or physical device. The next hardware test should use the existing R3 ZIP, not an extra experimental build.

## Gates
The existing packaging workflow runs its full software validation plus the log-parser selftest before packaging. This separate lab reports both reference and candidate results. It does not automatically change source, dispatch a game, or certify on-device performance. Future patches should be accepted only after all software checks pass and matched device telemetry is reviewed.

## Laboratory expansion
Compare both source trees with six P47 mirror configurations, including the pool-upload-disabled regression, copy coalescing, memory budget, signed view, encoded copy, pool binding, push journal and descriptor batching. Only CPU fixtures and software Vulkan; no new driver patch. Log analyzer records engine/title/driver ID/swapchain identity, separates explicitly disabled ASTC from absent telemetry, uses final sampled BC counters where available, and refuses a matched PASS on missing evidence. P23 etc_uploads is an aggregate compressed counter, not proof of ETC or ASTC. Synthetic test fixtures exercise the previously observed format-loss case without exposing user logs. A matched label still requires human confirmation of scene, cache, thermal and settings; no automated game performance certificate.
