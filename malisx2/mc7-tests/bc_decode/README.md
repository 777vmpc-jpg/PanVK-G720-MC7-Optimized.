# BC1-7 decoder test (MC7)

`src/vk/shaders/mali_bc_decode.comp` run on lavapipe (`runner.c`) and compared
with Pillow (BC1-5, BC7) and Mesa's own BPTC decoder (`ref.c` over
`mesa/src/util/format/texcompress_bptc_tmp.h`: BC6H and BC7 bit-exact),
plus the 16x16 u-interleaved layout and edge clipping. `gen_tables.py`
regenerates the BC6H/BC7 tables of the shader from that Mesa file.

    glslangValidator -V --target-env vulkan1.1 -o bc.spv src/vk/shaders/mali_bc_decode.comp
    python3 src/vk/gen_spirv_h.py --name mali_bc_decode_spv bc.spv src/vk/mali_bc_decode_spv.h
