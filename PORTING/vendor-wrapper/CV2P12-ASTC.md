# CV2P12 consolidation work (not a validated driver)

Base: CV2P11 stability. Its Actions run 49175989920 succeeded, but neither BC1 RGB (24.93 dB, max error 215) nor BC7 (22.76 dB, max error 183) passed the quality thresholds. Mask 0x0. No change to those gates.

## New candidate code
- BC4 SNORM and BC5 SNORM: signed endpoints, -128 clamp, signed palette, biased ASTC LDR output. These are **not enabled in runtime**. In the consumer, recover only the signed logical channels after sampling, including descriptor/view swizzles, dynamically indexed arrays, implicit/explicit LOD, gather, fetch, border colors, sparse operations and copies. BC5 physical alpha storage must not be confused with logical alpha.
- BC6H UFLOAT: candidate using pinned existing BC6 decoder and ASTC HDR CEM 11 fitting in LNS space. Positive finite FP16 constants can use HDR void extent. Need independent reference decode, quantization/quality validation, native HDR format and enabled feature, and device probes before runtime activation.
- BC6H SFLOAT: pending. ASTC HDR cannot encode general signed HDR texels without a representation change. Do not clamp negative values, use an unsigned HDR image as a signed texture, or claim support. Need reversible signed representation and filtering semantics verified by the host.
- BC1 RGB and BC7: CV2P11 candidate remains below quality gate. Need improved encoder including more partition and endpoint modes and independent ASTC decode validation.

## Acceptance
The sixteen BC format variants are counted separately. No ETC2/EAC or expanded RGBA fallback on strict host. ASTC applies to BC sampled images, not native framebuffer/depth/storage formats. Preserve ID9, 20:9, original resolution, and existing game stability changes. Do not package the final all-format ZIP before actual runtime integration and validation of all required formats. No APK changes in this branch.

A separate shader-validation workflow exercises candidate compilation and representation math only; it does not package a driver or indicate runtime support.
