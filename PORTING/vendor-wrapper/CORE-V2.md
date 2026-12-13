# Core v2 preparation — CV2P1

Base: W19, stock Mali ID9. Legacy Peanuts 0.2.1 keeps its existing exact-revision profiles, shader patches, 20:9 fitted picture and original render scale. No W20 diagnostics are carried over.

## Implemented in this branch

- Recognize the proposed dev.peanuts.app package and its colon-delimited subprocesses without inferring a runtime revision.
- In that shell, route real Vulkan instance/device entry points to the vendor, without the legacy NX memory, BCn, feature-report, shader or display hooks. Wrap vkCreateDevice only for a bounded startup inventory; pass the original create info unchanged.
- Inventory actual extension availability vs requested enablement, subgroup properties, native BC/ETC2/ASTC support, shader-stage atomics and compute limits.
- Test package isolation and retain the W19 regression tests.

## Upstream integration status

The Core v2 announcement reports CI-green shared PNK crates, streaming archives/shader split, rt-gpu-hal and rt-framegen, and synthetic LSFG smoke tests on Qualcomm with simulated Mali restrictions. The actual core-v2 source ref was not accessible in the queried igawa6/peanuts-native or seedds/nxnative repositories. The supplied Tracks A–E describe goals and proof bars, not a released ABI.

Do not claim the upstream Rust crates, ShadowBufferPool, LSFG dummy image, slab pooling, persistent cache or RenderGraph are implemented in this driver. They belong to the host unless its eventual ABI exposes a supported driver integration point. Never substitute a fabricated nullDescriptor capability or placed mapping success. Avoid double BCn conversion and double ownership of shadow buffers.

## Acceptance on real Mali-G720 MC7

1. Run the official Core v2 conformance APK on installed Mali stock without this bridge first. Record actual device, API, extensions/features, memory strategy, subgroup support and fg.chain_smoke result.
2. Compare CV2P1 only if the app permits custom HAL loading; check native device creation and verify no synthetic capability or duplicate resource policy.
3. Verify real LSFG output and pacing, resize/recreation, no monotonic RSS growth and no device loss; synthetic 8/8 is not real-device validation.
4. Use a repeatable canary and ABBA tests with same settings, power/thermal state and save, reporting FPS, p1 frametime, GPU/CPU time, RAM drift and power. Do not reduce resolution for comparisons.
5. Validate the exact Core v2 EngineConfig/LiveControls ABI and 20:9 native camera support when available. Do not inject old environment defaults into an unknown host; 20:9 remains a required acceptance criterion, not a proven Core v2 feature.
6. Preserve the W19 comparison baseline and track the unresolved Witcher torch/specular issue independently. No new APK in this repository.

This is a preparation branch and is not a validated Core v2 port.

## Preview 02

The proposed shell keeps native device dispatch. The startup report also
queries the KHR aliases when core queries are absent, avoids chaining
subgroup properties on Vulkan 1.0 devices, and distinguishes 16-wide
compute arithmetic from ballot and shuffle flags. It reports storage
limits without reserving memory or changing device creation.

For the separate stock 0.2.1 Witcher EU path only, two matching deferred
lighting variants receive an experimental RGB shoulder above unit peak.
Compare torch on/off, skin, sky, daytime and interiors against W19 at the
same exposure and resolution. The histogram may adapt to the new inputs.
Neither the upstream cause of clipping nor real-device performance is
established. The Core v2 native path never uses this rewrite.

## Preview 03

The two Preview 02 lighting rewrites were accepted but did not resolve
the reported clipping. They are removed. Stock 0.2.1 Witcher EU now
uses the two filmic output variants instead. RGB peak values through
0.5 pass unchanged, with a smooth approach to 1 above that. This is
a display compensation experiment, not evidence of a specific light
attenuation defect. It cannot reconstruct detail already lost upstream.

The legacy Witcher profile disables the 0.8 horizontal geometry transform.
Use 20:9 only with a matching native aspect plan and known build ID.
Otherwise use 16:9 Fit without stretching or changing the render scale.
The proposed Core v2 process still uses native Vulkan dispatch.
