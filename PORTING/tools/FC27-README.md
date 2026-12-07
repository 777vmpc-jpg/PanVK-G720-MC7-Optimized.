# FC27 local source tools
Pinned Peanuts checkout: igawa6/peanuts-native at 663e598b3c9381410eae6ba66be1afe7dbf587ce.
Prefer full rebuild with own shader_split package: bash PORTING/tools/build_fc27_library.sh <checkout> <package> <cache>.
Alternatively, with existing matching dmsh_vk.lib, Python 3.14 or backports.zstd and spirv-val:
python3 PORTING/tools/fc27_repair_library.py --peanuts <checkout> --input <original dmsh_vk.lib> --output <new dmsh_vk.lib>
This is an experimental local candidate, not a signed kit or official rebuilt library. Preserves the original header metadata for testing only; does not claim a new input digest. Never overwrites input or installs output. Aborts if any of the 14 keys are absent, incompatible or lack eligible output. Validates every target variant, preserves all original entries and modules, and tests a synthetic fixture in CI. The application can regenerate or reject a locally modified library; normal supported deployment needs a rebuilt/signed kit. Aspect remains unverified; use the read-only scanner on your own f570 main; no guessed address. No game files or APK distributed.
