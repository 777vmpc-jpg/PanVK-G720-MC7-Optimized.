# MC7 170 FC native memo candidate

Base: 169 (93547c652a76485ec906dc7c46e4e60340f411ec). The 169 physical game test still had slow scenes and incorrect celebration lighting despite all three half-float guards registering; the synthetic overflow fix is not proof of visual correctness.

Only FC with exact official b208 (= 0.2.2.1) restores the native host defaults DM_VK_GAR_MEMO=1 (address/length plus segment and sparse-map generations) and DM_VK_UBM_HASH=1 (uniform key, write epoch and changed range). Explicit user values still win. Keep GMEM_BYPASS=0, the crowd policy, texture converter blobs, full mip chains, original 148-derived 20:9 camera, and all 169 exposure shaders unchanged. Other hosts and games retain existing defaults. Diagnostics: host's bounded DM_VK_RT_LOG=256x1, 240 lines, exposes actual render-pass and shader-key/texture-input associations; no compute readbacks, no encoder disable. It does not prove a lighting fix.

CI tests extract the native b208 function from the pinned upstream checkout and exercise mocked generation changes (100,000 equality comparisons). The independent uniform test calls the upstream header on synthetic updates; it checks that every memo hit matches the current reference value. Neither test measures physical game performance. No captured game shaders or logs are included.
