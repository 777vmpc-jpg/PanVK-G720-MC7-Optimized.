# MC7 Native 0.2.1.1 (experimental)
Target: POCO X7 Pro (rodin), Dimensity 8400-Ultra, Mali-G720 MC7, 8 GiB class, Android 17 / HyperOS 4. Package dev.nxnative.android.mc7native. Independent development APK (debug signing; not the official Peanuts signature; later builds need a stable signing key for in-place updates).

Pinned sources:
- https://github.com/igawa6/peanuts-native/tree/8d8214e74b6050cc23cee4f8eccc7d1855d674d4
- https://github.com/skoghostz/cherry-native/tree/e378d15adf64812f48a5ea4d8fe9a6eaaef5c1b7
- https://github.com/Elphari97/MaliPeanutGPT/tree/6a7563f172cd1a39a29ee43e1e7ce06e4d815be2

Initial adaptations: reversible classic render pass defaults on FC, BOTW and Stray for the target phone; optional GPU-written texel-buffer workaround; Cherry's sharpening at 1:1 only when the user selects FSR and a per-game sharpness. Upstream game profiles, genuine native packer, shader translator, thermal protection and synchronization retained. No compulsory resolution reduction or frame interpolation. Original 123-N021 ID9 remains a separate optional driver, not embedded here.

Source distribution: Peanuts original source archive and exact MC7 diff, prepare.py and build workflow; retain all upstream notices. GPL-3.0-or-later for combined APK; Cherry GPL-3.0, MIT portions remain MIT. No games, ROMs, firmware, keys or credentials included. Build from your own dumps. Artifacts only, no Releases.

Not yet integrated: full Cherry Switch 2/Asterwake engine, shadow buffer and dirty-chunk implementation, BCn/ASTC backend, ZeroFG, further performance patches. The source inventory is for review, not a claim that those files have been merged. Real GPU validation is required, and 60 FPS is a target, not guaranteed.
