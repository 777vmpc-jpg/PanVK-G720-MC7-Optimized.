# MC7 118.40.148 (P94) — MalisX2 v0.7.2 second-pass review

Source release: https://github.com/bmdhacks/malisx2/releases/tag/v0.7.2
Pinned MalisX2 commit: 1a8e3cbe73abcca49870cfa892a3669cb294f291; pinned external Mesa: 2b7d7b56958ec5d5eecf30ca49df443085645fd1.
Retrieved all 174 tracked files (2773804 bytes); compared git blob SHA against each entry. This is the MalisX2 repository, not the whole external Mesa source tree.

## Portability / implementation decisions

| Area | upstream implementation | MC7 ID9 decision |
| --- | --- | --- |
| ASTC | mali_image_view.c precision choices, mali_format_table.c per-GPU capabilities | P93 retained: wide default for LDR UNORM, sRGB/HDR and explicit caller precision preserved. No capability spoof of native BC on unverified hardware. |
| Colour/HDR | mali_blend.c format-appropriate precision, mali_fb.c format-aware clears | Preserve native color space, native format, blend factors and caller state; no global gamma clamp. P94 specifically addresses a difference in existing MC7 FC P80 docked policy. |
| Depth/shadows | mali_fb.c architecture-dependent preload positions; mali_pipeline_state.c depth bias/early-Z | Low-level hardware descriptors, not Vulkan wrapper state. Do not copy preload slot numbers, change projection, reverse depth or force early-Z. Preserve depth/stencil and render-pass contract. |
| Image copies and resolves | mali_cmd_image.c exact format bit copying, mali_fb.c barriers before resolve | Keep existing P89 sRGB twins, P41 integer handling, full mips and native synchronization. No extra global barrier or unsafe removal. |
| Shader precision and optimization | mali_shader.c drop_trunc_before_f2i and hoist_trunc_over_clamp; dual-source and mediump lowering | P94 independently ports only direct single-use FP32 Trunc to 32-bit signed/unsigned integer conversion, same rounding. Fragment/compute only, exact reviewed host; skip relaxed precision/rounding/fast math/group decorations. Do not import broad NIR transformations, forced FP16, clamp hoisting or dual-source heuristics. |
| NonUniform | Mesa revision's NIR decorated sampled-image flow | P93 validated SPIR-V repair retained; device impact unknown. |
| Shader/pipeline cache | mali_pipeline.c stage cache keys, compile and link objects | P76/P93 native vendor cache identity and bounded title-specific caching retained. No foreign compiled GPU bytes or PGO training profile copied. |
| Command batching & descriptor state | mali_cmd_state.c CmdDrawRunARMSX2 with an explicit caller run contract and local push-descriptor state | Peanuts has a different replay ABI; no invented ARMSX2 command extension, no global bind/draw dedup, no FC crowd draw combining. Existing validated ID9 batching remains. |
| Memory | mali_bo_pool.c native executable/descriptor slab pool, kbase mem.c | P78/other existing ID9 wrapper memory policies retained; cannot allocate native proprietary descriptor BOs or replace kernel scheduling. |
| Kernel and GPU compiler | src/kbase, src/compiler and mesa-glue architecture-specific code | Native driver owns CSF/JM, AFBC, register allocation and GPU ISA. Not portable as settings or code into ID9. No Mesa driver substitution. |
| Measurement/build | src/measurement, release PGO, cross/meson | Profiling remains off for normal gameplay. Reuse P93 16 KiB ELF guard only. |

## FC 1080p candidate
The prior P80 mode 0 was docked; its multicomp FP32 targets do not receive the Inf hold used in handheld mode 1. The user now reports docked lighting wrong. Mode 3 applies the existing Inf-hold mechanism only when there is one active multichannel FP32 colour attachment, on exact FC Native 0.2.2.1 and DM_OPMODE=1 (including existing docked default). It does not change MRTs, B10G11R11, feedback-loop emulation, global NaN mode, or old twin selection. Explicit historical MC7_LIGHT_SET overrides continue to work. Atomic classification and mutex-protected publication fix the prior initialization race. This is a narrowly scoped candidate; infinite values can be intentional, so device confirmation is necessary.

No changes to FC 114/B5 crowd mirror, B5 deferred resource hold, DB 114 baseline and 144/145 textures and runtime policies, resolution 1x, Peanuts app handheld choice, prior GPU identity or package format. In-game internal dynamic resolution cannot be overridden by this work.

## Validation
Plain C fixture, sanitizer lane, before/after SPIR-V validation, old/new host policy and FP32 target classification tests, Android ARM64 and package checks. Physical testing remains pending. Read P94 FC lighting set (3 docked), P68 exposure pipeline float_kinds and P94 trunc counters in the next logs. No guaranteed 60 FPS or confirmed lighting correction.

## Upstream verified blob manifest

```
24736fada7bf6bdd213d9bd90016aa88b1055033  .gitignore
cd465eb10ef59df24e0262ac3cac7a46d7a9e269  AGENTS.md
1c1292990740e954950596ceb53a2dc7f945096c  LICENSE
efb1842438204864c4d7def607a49693454c4651  README.md
4c205c1f4f00f70ac7f43ff558cd1e07bc3541f2  cross/android-aarch64.ini
3443abb68bb151a5aa59c9a1de9c0f116f6c1cf3  cross/rocknix-aarch64.ini
56b6e85de54b80e8bdcc170ff9d699c73260d4c1  cross/rocknix-native.ini
3d2f2770cc6812f3a18ce3707b15defd6952c6d7  mali_icd.json.in
321dbd04828526bdf9b7d35f3f81053c6bff9e98  mesa-glue/meson.build
fe5c67ad3f96e4e91122de4336ca5194ed84192f  mesa-glue/src/c11/meson.build
f3dd1579e1ca15099464f713971890e684075442  mesa-glue/src/compiler/meson.build
2e97d323d2b0acd3a5891e9cffd4014b987940a1  mesa-glue/src/compiler/nir/meson.build
d697c2b40c9c0c078978cef2494c0f386ccdf50b  mesa-glue/src/compiler/rust/meson.build
93a82471655b6e8d96fe3a55fdc5035e2b088f70  mesa-glue/src/compiler/spirv/meson.build
e60cf54a03374c6573d259c4069e378e46a40f25  mesa-glue/src/meson.build
f396c1ffdbeb16f11b89323bc8b3ad400af3ad15  mesa-glue/src/panfrost/compiler/bifrost/meson.build
7bb2e981690696a5659cb71afe7f1b310b625edf  mesa-glue/src/panfrost/compiler/bifrost/valhall/meson.build
dfcd443dc334635dead0fb4c04e0a08a4c5b284e  mesa-glue/src/panfrost/compiler/kraid/meson.build
ad5adf90134d8ee49f2c8114af53336a1afdeed2  mesa-glue/src/panfrost/compiler/meson.build
80fbe9da54ef8423f19fa6f9ad5a5cbc62202c3e  mesa-glue/src/panfrost/compiler/midgard/meson.build
254441acba2bff4a4ee6301aaf34f021b31d0037  mesa-glue/src/panfrost/compiler/pan_kraid_always.c
a86cd845800cd76fe12abde0f996cfed4837bb2d  mesa-glue/src/panfrost/genxml/meson.build
7e981e5e1f527356e73af4a4ec8115967fab96c9  mesa-glue/src/panfrost/genxml/pandecode_v9_only.c
01326029b8c0bfbd2256afc4363e062eccbc0d16  mesa-glue/src/panfrost/lib/meson.build
c99e964c82e62fb279b66909dc125feb4f666be2  mesa-glue/src/panfrost/meson.build
de82695b350acd010d6e134570b7ac3c4603f5cd  mesa-glue/src/panfrost/model/meson.build
9bf19a657deb3a4c3233029d4e6773c279b66db6  mesa-glue/src/poly/cl/meson.build
74abb5b5e632eda7ee3722e35a0365d6e9c30f4c  mesa-glue/src/poly/meson.build
9ff49bff5635694b5e8f3798f59d0af210f8fc7b  mesa-glue/src/util/blake3/meson.build
08dedab2e1182a57b14382a570deafb8aa987b36  mesa-glue/src/util/format/meson.build
7a94faf6a8692635702d9a090c527126cf9c9f86  mesa-glue/src/util/meson.build
df3d897dbda571d68b81a0bc1b200a5ca7f8651f  mesa-glue/src/util/os_misc_android_props.c
970a568bca9b325a8ed5be8775d2c3807df6467e  mesa-glue/src/util/rust/meson.build
8e549ac21fb0b2c4b5b7dc0770dabf2333f6c37c  mesa-glue/src/vulkan/meson.build
c3741818bec0003bcc7f9c32f8501d1865ccf037  mesa-glue/src/vulkan/runtime/meson.build
9b4ada5458ba03ac32521a7fe9533aac32870217  mesa-glue/src/vulkan/util/meson.build
6769f7d9b92ec04abbf0c0ee3654c979e38607a1  mesa-glue/src/vulkan/wsi/meson.build
1435e4df4d67a63cf14472f67d6412e35f10f085  meson.build
51cb11788dffef5f2e5a978f184e5192a1cc8f16  meson.options
a09b32bfe24df133551b4756521ab6257631746b  src/compiler/gen_kraid_support.py
6d0a16d7b73ecdb7e983d7c0f5fa6c22cda7ba88  src/compiler/mali_compiler.c
a4d8b0b4c2070c1b0544225027438feb8e68b2ca  src/compiler/mali_compiler.h
ff205cc21b477acba381bbf6934d1847f27e62c5  src/kbase/cache.c
5fe8bade4d78b2ab09bb05ef32f769adad2afe87  src/kbase/context.c
8803dff6cfa38c36b29c8fef6827a75816150d37  src/kbase/csf.c
08c759f46f8c2836c24a260a6427aca5d87890c4  src/kbase/device.c
9c183453c9729d96630eb874c2a83e60f9b46dfd  src/kbase/jm.c
c446ab8ddc0b0df7b57afb4fdfb6440affcd66fa  src/kbase/kbase.h
7c6ad38a2d1a1bf3fcf0a00baf8887826be5b60a  src/kbase/kbase_priv.h
3f5be39c91c546a6963001a25e990bb5da106495  src/kbase/kcpu.c
76625661348af7b80a0a2f562a8d88b5af93a30a  src/kbase/mem.c
d03422bc970a5645c7cd274252155c764edeb096  src/kbase/props.c
aa62e85dd4e216ef81bd8b1c15cf0afcadd4758e  src/kbase/uapi.h
e63e66443e184d9624fa269a1883b370f00d1c92  src/kbase/uapi_jm.h
10ac7a6b82ac531602788acf12be85259d6d16c0  src/measurement/config.c
443c2604cf7db313bd0653f05a212df090a33aec  src/measurement/cpuprof.c
dc9d75fecf3b6a7697cef89886ecab35e6e25ced  src/measurement/mali_measure.h
bdfb07ccb43c487852b8b3ebcdef179edee24594  src/measurement/recorder.c
4645c6a296ee466b560a1603f9967e348eabcf0b  src/measurement/recorder_jm.c
5b697ab2f558b86a41c9f291da52181c744da141  src/measurement/timing.c
1c5a7da534fcbe4288b3a8a5cf0e2b2e4a1b61c4  src/measurement/timing_jm.c
21b347af3801a07812c7ef90f51171936cd2c27d  src/meson.build
aee8dff7ce89d134cc15f68c6cfd3186d6e56f98  src/vk/cl/mali_poly_indirect.h
3522e35e80342d0690afe491c7d4f172c7b50859  src/vk/cl/mali_tess.cl
887c59ef3400520b4ca9152f8f01c2090a5b44a2  src/vk/cl/mali_tessellator.h
4ed80c5587419293c0d6a68a6f28b8a2f3281171  src/vk/gen_shader_cache_id.py
1d1d302df1a69a6378fc945434364b7cb3a42885  src/vk/gen_spirv_h.py
ddb2bfc5ee326f351092b5515051f2e0def093db  src/vk/gen_waist_stubs.py
e8cc409a4abc40cb1443884e1377a76faef8b6f7  src/vk/mali_android.c
b19732b998a72622a2153f1c25db04d90b886827  src/vk/mali_arch.h
558fb865962f62a4a962d7fb3f75b706d50bba79  src/vk/mali_blend.c
f1edb9099d3924628d2a6c4f759eddc002a179f4  src/vk/mali_blend.h
539a7023bc1ba1ae688d599d5152a29997635dff  src/vk/mali_bo_pool.c
50ab67f58546c93e6ab5cec699685eaa11a6c10d  src/vk/mali_bo_pool.h
155fb532409c0a4db0446a843ef5bdb9630299d1  src/vk/mali_buffer.c
8d6a2b6ef0d8f19576e6194abf1cc4b19871d16b  src/vk/mali_cmd_buffer.c
ccc1a996fce786ce322fcddc0c2b9d674d4df5e0  src/vk/mali_cmd_buffer.h
64c0a70825198fc04975f33b75bf52fa1b91efcc  src/vk/mali_cmd_copy.c
0e73424eddffbf6415b71e37f4a3b6788f224f34  src/vk/mali_cmd_dispatch.c
faab40cb1351a1b7cb893309306e8093f14cf64f  src/vk/mali_cmd_draw.c
9450e8a43f309aedd86023c5bfc3129d647444db  src/vk/mali_cmd_draw.h
12f44ddcca292bbf6b18e4b438f36335c531cba2  src/vk/mali_cmd_draw_indirect.c
e6f1cba933a28e89bfc999c929349796ebc9c481  src/vk/mali_cmd_draw_poly.c
ca98918277a829e54caaa86a71d3ef76cba9721e  src/vk/mali_cmd_event.c
a864f42aa9d75044d2504cdb5da5150ff0dc7f53  src/vk/mali_cmd_gfx.h
c3267a814c54c4faacb76e20b705d235541db415  src/vk/mali_cmd_image.c
1f329d8469bf57f8ef6bfb2487b586da2a89e741  src/vk/mali_cmd_meta_gfx.c
28f09bc86351ed04fc3d3b405261d6e0875cef8d  src/vk/mali_cmd_query.c
ff3f2e77e3d697ea6390f432140efb021a0ce9a1  src/vk/mali_cmd_render.c
779c81b7da07eec67833df501d3eb4d2a0b66476  src/vk/mali_cmd_state.c
47327119c2eca7993172b7a53bf06a3c68f78a42  src/vk/mali_cmd_state.h
ba2e06f42974f14c7ad9c2b709d783a72fbebd31  src/vk/mali_cover.h
f684db44d73f213d5435d394d75013a563f33d57  src/vk/mali_cs.h
69280efccb340405c124ec6bed293b02ddb39dd1  src/vk/mali_cs_defs.h
08d02c77cd855102e93a1c9dd7fbd81b515658f1  src/vk/mali_descriptor_set.c
a7663670e2c538c227032a966837636b228f319f  src/vk/mali_descriptor_set.h
6d80dcd9e3ea03c92383e51a2561f833b690b30e  src/vk/mali_descriptor_set_layout.c
972dea4576bed75aeff161a99cb5a9377721abae  src/vk/mali_descriptor_set_layout.h
013da296ab925b2cb6a6c241c88108a21a545b5f  src/vk/mali_device.c
221637e2a04ffacd98f10d324525b9c6c8873a0c  src/vk/mali_device_memory.c
0d5b441c89715def1ac6610ef1839db5082eef90  src/vk/mali_event.c
cefd3794122a7b5fb6ade6a3befa65cfaa43f088  src/vk/mali_event.h
d47650da0cab33dc2e25165ed06e2f9494cee664  src/vk/mali_fb.c
e36a4d7878b06f49644d6397e01b6ae20829334a  src/vk/mali_format_table.c
4c1d6cf2398311fe7a0610f6a0295971b8eb12dc  src/vk/mali_formats.c
bc9b5fe06634ff243ff184ceba0194e922d8d27c  src/vk/mali_host_copy.c
e40af61170b3a2838ae7f2ed5832ab5834af222f  src/vk/mali_icd.c
8870899330d7cd8e7e0562a18662a50d16d566d1  src/vk/mali_icd.sym
a8a3111b1afbb2f604a34012378fff94baa66eb2  src/vk/mali_icd_android.sym
9cb5c3d868cb042e9cf3c40a8812af290eaabd23  src/vk/mali_image.c
aa4b0dfefb95150b726d711613bad0bfe3070553  src/vk/mali_image.h
2bcd2eab4f9b34e13d6619d234d6f86843f2960f  src/vk/mali_image_layout.c
a76134b452663a24b9374e7495d9fbaf43d14330  src/vk/mali_image_view.c
868ce52012786758167526f416a38029babed6d2  src/vk/mali_instance.c
4cb92e0b05610e9462bd14022a8e4270f7ea5e16  src/vk/mali_jm.h
a4a7a2b46e648fe0f91143d59789e70d80da7692  src/vk/mali_jm_cmd_buffer.c
ca9a9e5ce353a0120661ae0579cd832349a380a8  src/vk/mali_jm_cmd_dispatch.c
edfe4531988fd8989f0344b3e049ffcb05299057  src/vk/mali_jm_cmd_draw.c
6ad32222a246a3aa868105073abf39e7c66dbbdf  src/vk/mali_jm_cmd_draw_v7.c
2d4faa866a0e14e2eb423fbf043b14ee8a1f470a  src/vk/mali_jm_cmd_render.c
ae19b367554367b82c526de782f0ee6c8a1aaf22  src/vk/mali_jm_desc_v7.c
984aedddf17ba0bf812a4059696a968f11dd6955  src/vk/mali_jm_event.c
65eaaef13682f1450cf360879cdf21f2a38cebbf  src/vk/mali_jm_heap.c
b066b8e71144755701351bc630e02ba526feaf56  src/vk/mali_jm_idraw_nir.c
bc708a9aeb0054f233a54b753d33956c1dfdadf3  src/vk/mali_jm_query.c
8a3dd2ce9eb1be5d5d6e226236066ecb347d6756  src/vk/mali_jm_queue.c
d4ffda65aea76e6060a8eba75bad3f836fa80279  src/vk/mali_jm_sync_file.c
ab776b2f5ab055d6d5a40220e1761f9b791d6e57  src/vk/mali_layout_check.h
7cff050b8cb2030c360153b4ec37c17a61ebb2a9  src/vk/mali_memory.h
08b089abe442dcd2f26f8f1a93fea0d5ffd2aa89  src/vk/mali_nir_lower_bounded_loads.c
71801407a16a75f9a9dcf82585386db6129c63ac  src/vk/mali_nir_lower_descriptors.c
4c433edf2ed67ef9b93c8875541e8483f7a461fd  src/vk/mali_nir_lower_descriptors_v7.c
af66432577448faefd02096f3342a6e44ace1181  src/vk/mali_nir_lower_input_attachments.c
c76cc6670a5110029d792dd70498bf52e4501d9a  src/vk/mali_physical_device.c
c59099327b0315c6231b599d6123146a441b6851  src/vk/mali_pipeline.c
7c4eda90be6b9490549bd1ad9661d564a5002be1  src/vk/mali_pipeline.h
f06bb85a8e244187c053580d19650adfb6f97391  src/vk/mali_pipeline_state.c
4cce36ceee8e80bf859c8652982ec2c753f612be  src/vk/mali_query.c
4b4224a394f887cec2772a1ac9fcafe383be5a61  src/vk/mali_query.h
1517da162aba87b99d2092f0cc7cdc39b4439302  src/vk/mali_queue.c
be614d7a91c58f12b4067eb82bb26b5537c7321a  src/vk/mali_queue.h
9944d6323f0b75545ca12ad9cc390e97a7596d55  src/vk/mali_rsd_v7.h
882928ab6abb97b4bb4ca9ca263d1657379e973b  src/vk/mali_sampler.c
074758db238d3b7ae25e79d37893422710481f60  src/vk/mali_shader.c
a26130db9eaf02b40bef98c8638b841e85b80de4  src/vk/mali_shader.h
5b692ccd8a9b7dd8dd594710ad97f8572fe09709  src/vk/mali_sync.c
8bcf81179b2de75a0d6689b5ee177caedb4357eb  src/vk/mali_sync_file.c
12c09bbe44bd15fc71be2e893713a94578914d65  src/vk/mali_tess_cpu.c
6143da6634252ce7b86b5e1dfe23f7e2a59d1788  src/vk/mali_tess_pattern.h
1fa349c9c7ab2843020da9e1c29c966483dc3382  src/vk/mali_version.h.in
4fce9dcc2942b8d7c6780ed2615b1a43eccdd963  src/vk/mali_vk.h
1620a7c8264041547155c563e291beb95ba69ba1  src/vk/mali_waist.c
1dfbf7fbc4e67ad420883a0f6c5b29442128f6a4  src/vk/mali_waist.h
c0d6da6dbf2eddc90dae8a252af363e18f88f3b0  src/vk/mali_wsi.c
a36d5038548c7930139914fd1d107e1241622bfa  src/vk/mali_wsi.h
e8a89c10f8927de53e95dba890d81c2161d173fb  src/vk/mali_wsi_fbdev.c
38bcbfafce07fc3486d605fb4851540ddfdd0ec0  src/vk/mali_wsi_linux.c
0befbf7f9b2fa5d645685f61f7d41b6a973aa9f1  src/vk/waist.txt
e3b3083760695c7c808eb8395fbe979a185352f7  subprojects/bitflags-2-rs.wrap
1a293b296a32a72ac1312799969c6aaf23bab321  subprojects/packagefiles/bitflags-2-rs/meson.build
f835cb4fcb26935df7f5e8bd0bb30f82c4177bd3  subprojects/packagefiles/paste-1-rs/meson.build
93efcc8addaf4975afed255fdd51e761e97c0741  subprojects/packagefiles/proc-macro2-1-rs/meson.build
05113e911b6700fa062d89b12b5299339534803a  subprojects/packagefiles/quote-1-rs/meson.build
55b9549e04e862a488ae1f48e9bc4c8b18411af3  subprojects/packagefiles/rustc-hash-2-rs/meson.build
81f3bee2fd42615ace04c328c33c8c73d43fa53f  subprojects/packagefiles/syn-2-rs/meson.build
fe5aacfce6ab6eeeaf7b06f4d7f61e0aba5a378e  subprojects/packagefiles/unicode-ident-1-rs/meson.build
3864223b98e97baec16b6182eb426071073fa126  subprojects/packagefiles/xml-rs/meson.build
fb8e48d94fcacc27b6ff2ce96d6b486871fdf0af  subprojects/paste-1-rs.wrap
fdc3fe070251f184e79245de8007a2b6636efc4f  subprojects/proc-macro2-1-rs.wrap
ae9c7bef378ac3e32a920011108e1e54c31e3c6b  subprojects/quote-1-rs.wrap
c19a1757e99c4335ce56a84f67694d03b50cd9c0  subprojects/rustc-hash-2-rs.wrap
ab6b451a553e926a741e4861a1a8b47a0214aab7  subprojects/syn-2-rs.wrap
439c42c9a4c14e62bee150b6b33ab881017b7028  subprojects/unicode-ident-1-rs.wrap
a60a011b478e3ffe551e828c41674012bd467ceb  subprojects/xml-rs.wrap
```
