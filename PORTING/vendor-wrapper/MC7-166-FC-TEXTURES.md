# 166: FC 27 measured texture / exposure policy

Target: exact official NXNative b208 FC title (0100C49025D3E000). No forced resolution reduction. The 165 camera (native 20:9) and P94 remain; the exposure twin uses the reference's explicit-bind behavior with safe restoration at pass exit. No claim about the actual stadium lighting until the game is tested.

On 2026-12-22, the user ran the paired stock Vulkan tests on a Mali-G720 MC7 r49p1. The medians of GPU timing repetitions after warm-up:
* BC7 1024x1024: RGBA8 4.612 ms vs ASTC 599.812 ms; all 4,194,304 decoded channels exact; ASTC 44.93% of pixels had >8/255 error in at least one channel. ASTC allocation 1 MiB; expanded RGBA8 ~4.06 MiB. Native filtering tests were GPU timestamps of an 8-tap compute shader, not game frame time.
* BC4/5 512x512: native R8/RG8 ~0.319/0.516 ms vs ASTC ~2.175/3.822 ms; native channels within rounding 1 of the independent reference. Signed and HDR keep R8/RG8 SNORM and RGBA16F respectively. ETC2/EAC was not selected (more quality error and/or conversion work).
* BC1 RGB 512x512: new decoder ~0.467 ms vs ASTC ~197.714 ms; BC1 RGBA1, BC2, BC3 ~0.442/0.493/0.604 ms. BC1/BC3 at 1024x1024 ~1.467/2.759 ms. All six independent decode tests returned zero different channels after the original S3TC shader crashed at pipeline creation. The exact replacement GLSL tested on the phone is built without SPIR-V optimization in CI. It uses disjoint descriptor-backed buffer ranges and the existing 56-byte push structure. No direct vendor HAL loading.
* BC6H sample was checked against decoded half-float values; not an independent BC6 decoder proof. No conversion to LDR.

FC now uses exact decoded representations for emulated BC (including UNORM/sRGB twins). Native ASTC and other game policies are not changed. Disable redundant transcoder probes for FC only. The larger decoded textures increase memory use; measure RAM and frame pacing during actual menu, presentation and gameplay before asserting improvement. No target FPS is guaranteed.
