/* SPDX-License-Identifier: GPL-3.0-or-later
 * P41 (118.40.69): texel buffer bit probe. Hogwarts' forward lighting reads
 * light records and the light grid through texel buffers whose 32-bit words
 * hold integers and packed halves read as floats (the Switch moves the
 * bits). Whether this GPU keeps denormal and NaN bits through a float texel
 * fetch, converts across float / integer view formats, or keeps them on a
 * float texel store is not documented. The first primary command buffer
 * the host begins records one 16-lane dispatch that reads 16 bit patterns
 * every way and writes what it got; about 600 command buffers later the
 * results are logged (one line per way, mismatches as index:in>out).
 * MC7_TEXEL_PROBE=0 off. Shader: mc7_texel_probe.comp (glslang -V
 * --target-env vulkan1.1, spirv-opt --strip-debug). */
#pragma once
static const uint32_t mc7_tp_spv[]={
    0x07230203,0x00010300,0x0008000b,0x000000d9,0x00000000,0x00020011,0x00000001,0x00020011,
    0x0000002e,0x00020011,0x0000002f,0x00020011,0x00000038,0x0006000b,0x00000001,0x4c534c47,
    0x6474732e,0x3035342e,0x00000000,0x0003000e,0x00000000,0x00000001,0x0006000f,0x00000005,
    0x00000004,0x6e69616d,0x00000000,0x0000000b,0x00060010,0x00000004,0x00000011,0x00000010,
    0x00000001,0x00000001,0x00040047,0x0000000b,0x0000000b,0x0000001b,0x00040047,0x00000012,
    0x00000006,0x00000004,0x00030047,0x00000013,0x00000002,0x00050048,0x00000013,0x00000000,
    0x00000023,0x00000000,0x00040047,0x00000015,0x00000021,0x00000005,0x00040047,0x00000015,
    0x00000022,0x00000000,0x00040047,0x00000020,0x00000021,0x00000000,0x00040047,0x00000020,
    0x00000022,0x00000000,0x00040047,0x00000033,0x00000021,0x00000001,0x00040047,0x00000033,
    0x00000022,0x00000000,0x00040047,0x00000041,0x00000021,0x00000002,0x00040047,0x00000041,
    0x00000022,0x00000000,0x00040047,0x0000004f,0x00000021,0x00000003,0x00040047,0x0000004f,
    0x00000022,0x00000000,0x00040047,0x0000005c,0x00000021,0x00000004,0x00040047,0x0000005c,
    0x00000022,0x00000000,0x00030047,0x0000007a,0x00000019,0x00040047,0x0000007a,0x00000021,
    0x00000006,0x00040047,0x0000007a,0x00000022,0x00000000,0x00030047,0x00000082,0x00000019,
    0x00040047,0x00000082,0x00000021,0x00000007,0x00040047,0x00000082,0x00000022,0x00000000,
    0x00030047,0x0000008a,0x00000019,0x00040047,0x0000008a,0x00000021,0x00000008,0x00040047,
    0x0000008a,0x00000022,0x00000000,0x00030047,0x00000094,0x00000019,0x00040047,0x00000094,
    0x00000021,0x00000009,0x00040047,0x00000094,0x00000022,0x00000000,0x00040047,0x000000d8,
    0x0000000b,0x00000019,0x00020013,0x00000002,0x00030021,0x00000003,0x00000002,0x00040015,
    0x00000006,0x00000020,0x00000000,0x00040020,0x00000007,0x00000007,0x00000006,0x00040017,
    0x00000009,0x00000006,0x00000003,0x00040020,0x0000000a,0x00000001,0x00000009,0x0004003b,
    0x0000000a,0x0000000b,0x00000001,0x0004002b,0x00000006,0x0000000c,0x00000000,0x00040020,
    0x0000000d,0x00000001,0x00000006,0x0004002b,0x00000006,0x00000011,0x00000100,0x0003001d,
    0x00000012,0x00000006,0x0003001e,0x00000013,0x00000012,0x00040020,0x00000014,0x0000000c,
    0x00000013,0x0004003b,0x00000014,0x00000015,0x0000000c,0x00040015,0x00000016,0x00000020,
    0x00000001,0x0004002b,0x00000016,0x00000017,0x00000000,0x00030016,0x0000001c,0x00000020,
    0x00090019,0x0000001d,0x0000001c,0x00000005,0x00000000,0x00000000,0x00000000,0x00000001,
    0x00000000,0x0003001b,0x0000001e,0x0000001d,0x00040020,0x0000001f,0x00000000,0x0000001e,
    0x0004003b,0x0000001f,0x00000020,0x00000000,0x00040017,0x00000025,0x0000001c,0x00000004,
    0x00040020,0x00000029,0x0000000c,0x00000006,0x0004002b,0x00000006,0x0000002c,0x00000010,
    0x00090019,0x00000030,0x00000006,0x00000005,0x00000000,0x00000000,0x00000000,0x00000001,
    0x00000000,0x0003001b,0x00000031,0x00000030,0x00040020,0x00000032,0x00000000,0x00000031,
    0x0004003b,0x00000032,0x00000033,0x00000000,0x00040017,0x00000038,0x00000006,0x00000004,
    0x0004002b,0x00000006,0x0000003d,0x00000020,0x0004003b,0x0000001f,0x00000041,0x00000000,
    0x0004002b,0x00000006,0x0000004b,0x00000030,0x0004003b,0x00000032,0x0000004f,0x00000000,
    0x0004002b,0x00000006,0x00000058,0x00000040,0x0004003b,0x0000001f,0x0000005c,0x00000000,
    0x0004002b,0x00000016,0x0000005f,0x00000002,0x0004002b,0x00000006,0x00000065,0x00000003,
    0x00040020,0x0000006a,0x00000007,0x0000001c,0x0004002b,0x00000006,0x00000071,0x00000050,
    0x00090019,0x00000078,0x0000001c,0x00000005,0x00000000,0x00000000,0x00000000,0x00000002,
    0x00000003,0x00040020,0x00000079,0x00000000,0x00000078,0x0004003b,0x00000079,0x0000007a,
    0x00000000,0x00090019,0x00000080,0x0000001c,0x00000005,0x00000000,0x00000000,0x00000000,
    0x00000002,0x00000000,0x00040020,0x00000081,0x00000000,0x00000080,0x0004003b,0x00000081,
    0x00000082,0x00000000,0x00090019,0x00000088,0x00000006,0x00000005,0x00000000,0x00000000,
    0x00000000,0x00000002,0x00000021,0x00040020,0x00000089,0x00000000,0x00000088,0x0004003b,
    0x00000089,0x0000008a,0x00000000,0x00090019,0x00000092,0x00000006,0x00000005,0x00000000,
    0x00000000,0x00000000,0x00000002,0x00000000,0x00040020,0x00000093,0x00000000,0x00000092,
    0x0004003b,0x00000093,0x00000094,0x00000000,0x0004002b,0x00000006,0x000000a2,0x00000070,
    0x00020014,0x000000a7,0x0004002b,0x00000006,0x000000a9,0x00000001,0x0004002b,0x00000006,
    0x000000ad,0x00000080,0x0004002b,0x00000006,0x000000bc,0x00000090,0x0004002b,0x00000006,
    0x000000c5,0x000000a0,0x0004002b,0x00000006,0x000000cc,0x00000048,0x0004002b,0x00000006,
    0x000000cd,0x00000002,0x0004002b,0x00000006,0x000000ce,0x00000108,0x0004002b,0x00000006,
    0x000000d4,0x00000060,0x0004002b,0x00000006,0x000000d6,0xc0ffee41,0x0006002c,0x00000009,
    0x000000d8,0x0000002c,0x000000a9,0x000000a9,0x00050036,0x00000002,0x00000004,0x00000000,
    0x00000003,0x000200f8,0x00000005,0x0004003b,0x00000007,0x00000008,0x00000007,0x0004003b,
    0x00000007,0x00000010,0x00000007,0x0004003b,0x0000006a,0x0000006b,0x00000007,0x0004003b,
    0x0000006a,0x0000009c,0x00000007,0x0004003b,0x0000006a,0x000000b5,0x00000007,0x00050041,
    0x0000000d,0x0000000e,0x0000000b,0x0000000c,0x0004003d,0x00000006,0x0000000f,0x0000000e,
    0x0003003e,0x00000008,0x0000000f,0x0003003e,0x00000010,0x00000011,0x0004003d,0x00000006,
    0x00000018,0x00000010,0x00050080,0x00000006,0x00000019,0x00000018,0x0000000c,0x0004003d,
    0x00000006,0x0000001a,0x00000008,0x00050080,0x00000006,0x0000001b,0x00000019,0x0000001a,
    0x0004003d,0x0000001e,0x00000021,0x00000020,0x0004003d,0x00000006,0x00000022,0x00000008,
    0x0004007c,0x00000016,0x00000023,0x00000022,0x00040064,0x0000001d,0x00000024,0x00000021,
    0x0005005f,0x00000025,0x00000026,0x00000024,0x00000023,0x00050051,0x0000001c,0x00000027,
    0x00000026,0x00000000,0x0004007c,0x00000006,0x00000028,0x00000027,0x00060041,0x00000029,
    0x0000002a,0x00000015,0x00000017,0x0000001b,0x0003003e,0x0000002a,0x00000028,0x0004003d,
    0x00000006,0x0000002b,0x00000010,0x00050080,0x00000006,0x0000002d,0x0000002b,0x0000002c,
    0x0004003d,0x00000006,0x0000002e,0x00000008,0x00050080,0x00000006,0x0000002f,0x0000002d,
    0x0000002e,0x0004003d,0x00000031,0x00000034,0x00000033,0x0004003d,0x00000006,0x00000035,
    0x00000008,0x0004007c,0x00000016,0x00000036,0x00000035,0x00040064,0x00000030,0x00000037,
    0x00000034,0x0005005f,0x00000038,0x00000039,0x00000037,0x00000036,0x00050051,0x00000006,
    0x0000003a,0x00000039,0x00000000,0x00060041,0x00000029,0x0000003b,0x00000015,0x00000017,
    0x0000002f,0x0003003e,0x0000003b,0x0000003a,0x0004003d,0x00000006,0x0000003c,0x00000010,
    0x00050080,0x00000006,0x0000003e,0x0000003c,0x0000003d,0x0004003d,0x00000006,0x0000003f,
    0x00000008,0x00050080,0x00000006,0x00000040,0x0000003e,0x0000003f,0x0004003d,0x0000001e,
    0x00000042,0x00000041,0x0004003d,0x00000006,0x00000043,0x00000008,0x0004007c,0x00000016,
    0x00000044,0x00000043,0x00040064,0x0000001d,0x00000045,0x00000042,0x0005005f,0x00000025,
    0x00000046,0x00000045,0x00000044,0x00050051,0x0000001c,0x00000047,0x00000046,0x00000000,
    0x0004007c,0x00000006,0x00000048,0x00000047,0x00060041,0x00000029,0x00000049,0x00000015,
    0x00000017,0x00000040,0x0003003e,0x00000049,0x00000048,0x0004003d,0x00000006,0x0000004a,
    0x00000010,0x00050080,0x00000006,0x0000004c,0x0000004a,0x0000004b,0x0004003d,0x00000006,
    0x0000004d,0x00000008,0x00050080,0x00000006,0x0000004e,0x0000004c,0x0000004d,0x0004003d,
    0x00000031,0x00000050,0x0000004f,0x0004003d,0x00000006,0x00000051,0x00000008,0x0004007c,
    0x00000016,0x00000052,0x00000051,0x00040064,0x00000030,0x00000053,0x00000050,0x0005005f,
    0x00000038,0x00000054,0x00000053,0x00000052,0x00050051,0x00000006,0x00000055,0x00000054,
    0x00000000,0x00060041,0x00000029,0x00000056,0x00000015,0x00000017,0x0000004e,0x0003003e,
    0x00000056,0x00000055,0x0004003d,0x00000006,0x00000057,0x00000010,0x00050080,0x00000006,
    0x00000059,0x00000057,0x00000058,0x0004003d,0x00000006,0x0000005a,0x00000008,0x00050080,
    0x00000006,0x0000005b,0x00000059,0x0000005a,0x0004003d,0x0000001e,0x0000005d,0x0000005c,
    0x0004003d,0x00000006,0x0000005e,0x00000008,0x000500c2,0x00000006,0x00000060,0x0000005e,
    0x0000005f,0x0004007c,0x00000016,0x00000061,0x00000060,0x00040064,0x0000001d,0x00000062,
    0x0000005d,0x0005005f,0x00000025,0x00000063,0x00000062,0x00000061,0x0004003d,0x00000006,
    0x00000064,0x00000008,0x000500c7,0x00000006,0x00000066,0x00000064,0x00000065,0x0005004d,
    0x0000001c,0x00000067,0x00000063,0x00000066,0x0004007c,0x00000006,0x00000068,0x00000067,
    0x00060041,0x00000029,0x00000069,0x00000015,0x00000017,0x0000005b,0x0003003e,0x00000069,
    0x00000068,0x0004003d,0x00000006,0x0000006c,0x00000008,0x00060041,0x00000029,0x0000006d,
    0x00000015,0x00000017,0x0000006c,0x0004003d,0x00000006,0x0000006e,0x0000006d,0x0004007c,
    0x0000001c,0x0000006f,0x0000006e,0x0003003e,0x0000006b,0x0000006f,0x0004003d,0x00000006,
    0x00000070,0x00000010,0x00050080,0x00000006,0x00000072,0x00000070,0x00000071,0x0004003d,
    0x00000006,0x00000073,0x00000008,0x00050080,0x00000006,0x00000074,0x00000072,0x00000073,
    0x0004003d,0x0000001c,0x00000075,0x0000006b,0x0004007c,0x00000006,0x00000076,0x00000075,
    0x00060041,0x00000029,0x00000077,0x00000015,0x00000017,0x00000074,0x0003003e,0x00000077,
    0x00000076,0x0004003d,0x00000078,0x0000007b,0x0000007a,0x0004003d,0x00000006,0x0000007c,
    0x00000008,0x0004007c,0x00000016,0x0000007d,0x0000007c,0x0004003d,0x0000001c,0x0000007e,
    0x0000006b,0x00070050,0x00000025,0x0000007f,0x0000007e,0x0000007e,0x0000007e,0x0000007e,
    0x00040063,0x0000007b,0x0000007d,0x0000007f,0x0004003d,0x00000080,0x00000083,0x00000082,
    0x0004003d,0x00000006,0x00000084,0x00000008,0x0004007c,0x00000016,0x00000085,0x00000084,
    0x0004003d,0x0000001c,0x00000086,0x0000006b,0x00070050,0x00000025,0x00000087,0x00000086,
    0x00000086,0x00000086,0x00000086,0x00040063,0x00000083,0x00000085,0x00000087,0x0004003d,
    0x00000088,0x0000008b,0x0000008a,0x0004003d,0x00000006,0x0000008c,0x00000008,0x0004007c,
    0x00000016,0x0000008d,0x0000008c,0x0004003d,0x00000006,0x0000008e,0x00000008,0x00060041,
    0x00000029,0x0000008f,0x00000015,0x00000017,0x0000008e,0x0004003d,0x00000006,0x00000090,
    0x0000008f,0x00070050,0x00000038,0x00000091,0x00000090,0x00000090,0x00000090,0x00000090,
    0x00040063,0x0000008b,0x0000008d,0x00000091,0x0004003d,0x00000092,0x00000095,0x00000094,
    0x0004003d,0x00000006,0x00000096,0x00000008,0x0004007c,0x00000016,0x00000097,0x00000096,
    0x0004003d,0x00000006,0x00000098,0x00000008,0x00060041,0x00000029,0x00000099,0x00000015,
    0x00000017,0x00000098,0x0004003d,0x00000006,0x0000009a,0x00000099,0x00070050,0x00000038,
    0x0000009b,0x0000009a,0x0000009a,0x0000009a,0x0000009a,0x00040063,0x00000095,0x00000097,
    0x0000009b,0x0004003d,0x00000006,0x0000009d,0x00000008,0x00060041,0x00000029,0x0000009e,
    0x00000015,0x00000017,0x0000009d,0x0004003d,0x00000006,0x0000009f,0x0000009e,0x0004007c,
    0x0000001c,0x000000a0,0x0000009f,0x0003003e,0x0000009c,0x000000a0,0x0004003d,0x00000006,
    0x000000a1,0x00000010,0x00050080,0x00000006,0x000000a3,0x000000a1,0x000000a2,0x0004003d,
    0x00000006,0x000000a4,0x00000008,0x00050080,0x00000006,0x000000a5,0x000000a3,0x000000a4,
    0x0004003d,0x0000001c,0x000000a6,0x0000009c,0x0004009c,0x000000a7,0x000000a8,0x000000a6,
    0x000600a9,0x00000006,0x000000aa,0x000000a8,0x000000a9,0x0000000c,0x00060041,0x00000029,
    0x000000ab,0x00000015,0x00000017,0x000000a5,0x0003003e,0x000000ab,0x000000aa,0x0004003d,
    0x00000006,0x000000ac,0x00000010,0x00050080,0x00000006,0x000000ae,0x000000ac,0x000000ad,
    0x0004003d,0x00000006,0x000000af,0x00000008,0x00050080,0x00000006,0x000000b0,0x000000ae,
    0x000000af,0x0004003d,0x0000001c,0x000000b1,0x0000009c,0x0004009d,0x000000a7,0x000000b2,
    0x000000b1,0x000600a9,0x00000006,0x000000b3,0x000000b2,0x000000a9,0x0000000c,0x00060041,
    0x00000029,0x000000b4,0x00000015,0x00000017,0x000000b0,0x0003003e,0x000000b4,0x000000b3,
    0x0004003d,0x00000006,0x000000b6,0x00000008,0x00050080,0x00000006,0x000000b7,0x0000003d,
    0x000000b6,0x00060041,0x00000029,0x000000b8,0x00000015,0x00000017,0x000000b7,0x0004003d,
    0x00000006,0x000000b9,0x000000b8,0x0004007c,0x0000001c,0x000000ba,0x000000b9,0x0003003e,
    0x000000b5,0x000000ba,0x0004003d,0x00000006,0x000000bb,0x00000010,0x00050080,0x00000006,
    0x000000bd,0x000000bb,0x000000bc,0x0004003d,0x00000006,0x000000be,0x00000008,0x00050080,
    0x00000006,0x000000bf,0x000000bd,0x000000be,0x0004003d,0x0000001c,0x000000c0,0x000000b5,
    0x0004006e,0x00000016,0x000000c1,0x000000c0,0x0004007c,0x00000006,0x000000c2,0x000000c1,
    0x00060041,0x00000029,0x000000c3,0x00000015,0x00000017,0x000000bf,0x0003003e,0x000000c3,
    0x000000c2,0x0004003d,0x00000006,0x000000c4,0x00000010,0x00050080,0x00000006,0x000000c6,
    0x000000c4,0x000000c5,0x0004003d,0x00000006,0x000000c7,0x00000008,0x00050080,0x00000006,
    0x000000c8,0x000000c6,0x000000c7,0x0004003d,0x0000001c,0x000000c9,0x000000b5,0x0004006d,
    0x00000006,0x000000ca,0x000000c9,0x00060041,0x00000029,0x000000cb,0x00000015,0x00000017,
    0x000000c8,0x0003003e,0x000000cb,0x000000ca,0x000300e1,0x000000a9,0x000000cc,0x000400e0,
    0x000000cd,0x000000cd,0x000000ce,0x0004003d,0x00000006,0x000000cf,0x00000008,0x000500aa,
    0x000000a7,0x000000d0,0x000000cf,0x0000000c,0x000300f7,0x000000d2,0x00000000,0x000400fa,
    0x000000d0,0x000000d1,0x000000d2,0x000200f8,0x000000d1,0x0004003d,0x00000006,0x000000d3,
    0x00000010,0x00050080,0x00000006,0x000000d5,0x000000d3,0x000000d4,0x00060041,0x00000029,
    0x000000d7,0x00000015,0x00000017,0x000000d5,0x0003003e,0x000000d7,0x000000d6,0x000200f9,
    0x000000d2,0x000200f8,0x000000d2,0x000100fd,0x00010038
};
static const uint32_t mc7_tp_in[16]={
    0x00000001u,0x0000000Fu,0x00000F80u,0x007FFFFFu,   /* denormals (small integers) */
    0x00800000u,0x3F800000u,0x00003C00u,0x3C000000u,   /* min normal, 1.0, half2(1,0), half2(0,1) */
    0x7F800000u,0x7FC00000u,0x7F800001u,0x7FC12345u,   /* +inf, qNaN, sNaN, NaN payload */
    0xFFFFFFFFu,0x80000001u,0x12345678u,0x00010002u};  /* -1, -denormal, plain bits, two shorts */
/* 118.40.72: floats for the float -> integer conversions (Maxwell's F2I
 * saturates: NaN -> 0, past the range -> the nearest end) */
static const float mc7_tp_f[16]={0.5f,-0.5f,1.5f,-1.5f,3e9f,-3e9f,1e20f,-1e20f,
    __builtin_inff(),-__builtin_inff(),__builtin_nanf(""),2147483520.0f,-2147483648.0f,5e9f,131008.0f,-1e-45f};
enum { MC7_TP_BYTES=8192, MC7_TP_OUT=256, MC7_TP_ROWS=6 };
static atomic_int mc7_tp_state;   /* 0 idle, 1 recording, 2 recorded, 3 reported / off */
static atomic_uint mc7_tp_begins;
static volatile uint32_t *mc7_tp_ptr;
static VkDevice mc7_tp_dev;
static VkPipeline mc7_tp_pipe;static VkPipelineLayout mc7_tp_pl;static VkDescriptorSet mc7_tp_set;
static bool mc7_tp_on(void){
    const char *e=getenv("MC7_TEXEL_PROBE");
    return nx_compat_mode()&&(!e||strcmp(e,"0"));
}
static void mc7_tp_row(const char *what,const volatile uint32_t *got){
    char b[640];int n=0;unsigned ok=0;
    for(unsigned i=0;i<16;i++){
        if(got[i]==mc7_tp_in[i]){ok++;continue;}
        if(n<(int)sizeof(b)-40)n+=snprintf(b+n,sizeof(b)-n," %u:%08x>%08x",i,mc7_tp_in[i],got[i]);
    }
    if(!n)snprintf(b,sizeof(b)," -");
    LOGI("P41 texel probe %s: %u/16 bits kept;%s",what,ok,b);
}
static void mc7_tp_row2(const char *what,const volatile uint32_t *got,const uint32_t *want,const uint32_t *in){
    char b[720];int n=0;unsigned ok=0;
    for(unsigned i=0;i<16;i++){
        if(got[i]==want[i]){ok++;continue;}
        if(n<(int)sizeof(b)-48)n+=snprintf(b+n,sizeof(b)-n," %u:%08x>%08x(want %08x)",i,in[i],got[i],want[i]);
    }
    if(!n)snprintf(b,sizeof(b)," -");
    LOGI("P41 texel probe %s: %u/16 as on the Switch;%s",what,ok,b);
}
static void mc7_tp_report(void){
    const volatile uint32_t *p=mc7_tp_ptr;if(!p)return;
    atomic_thread_fence(memory_order_seq_cst);
    if(p[MC7_TP_OUT+MC7_TP_ROWS*16]!=0xC0FFEE41u){
        static int again;
        LOGI("P41 texel probe: no result (sentinel %08x)%s",p[MC7_TP_OUT+MC7_TP_ROWS*16],again<3?", recorded again":"");
        atomic_store(&mc7_tp_begins,0);atomic_store(&mc7_tp_state,again++<3?0:3);return;}
    static const char *rows[MC7_TP_ROWS]={"float read of an R32F view","uint read of an R32F view",
        "float read of an R32UI view","uint read of an R32UI view","float read of an RGBA32F view","float copy through a storage buffer"};
    for(unsigned r=0;r<MC7_TP_ROWS;r++)mc7_tp_row(rows[r],p+MC7_TP_OUT+r*16);
    mc7_tp_row("float store to an R32F storage view",p+4096/4);
    mc7_tp_row("float store (no format) to an R32UI storage view",p+4352/4);
    mc7_tp_row("uint store to an R32UI storage view",p+4608/4);
    mc7_tp_row("uint store (no format) to an R32F storage view",p+4864/4);
    {   uint32_t want[4][16],fb[16];memcpy(fb,mc7_tp_f,sizeof(fb));
        for(unsigned i=0;i<16;i++){
            uint32_t u=mc7_tp_in[i],e=(u>>23)&255u,m=u&0x7fffffu;
            want[0][i]=e==255&&m;want[1][i]=e==255&&!m;
            float y=mc7_tp_f[i];
            want[2][i]=y!=y?0u:y>=2147483648.0f?0x7fffffffu:y<-2147483648.0f?0x80000000u:(uint32_t)(int32_t)y;
            want[3][i]=y!=y||y<=0.0f?0u:y>=4294967296.0f?0xffffffffu:(uint32_t)y;
        }
        mc7_tp_row2("isnan",p+MC7_TP_OUT+7*16,want[0],mc7_tp_in);
        mc7_tp_row2("isinf",p+MC7_TP_OUT+8*16,want[1],mc7_tp_in);
        mc7_tp_row2("float to int",p+MC7_TP_OUT+9*16,want[2],fb);
        mc7_tp_row2("float to uint",p+MC7_TP_OUT+10*16,want[3],fb);
    }
    atomic_store(&mc7_tp_state,3);
}
/* Called after the host's vkBeginCommandBuffer succeeded. */
static void mc7_tp_begin(VkDevice dev,VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    int st=atomic_load(&mc7_tp_state);
    if(st==3)return;
    if(st==2){if(dev==mc7_tp_dev&&atomic_fetch_add(&mc7_tp_begins,1)==600)mc7_tp_report();return;}
    if(st!=0||!bi||bi->pInheritanceInfo||!mc7_tp_on())return;
    int expect=0;if(!atomic_compare_exchange_strong(&mc7_tp_state,&expect,1))return;
    if(mc7_tp_pipe&&dev!=mc7_tp_dev){atomic_store(&mc7_tp_state,0);return;}
    VkPipeline pipe=mc7_tp_pipe;VkPipelineLayout pl=mc7_tp_pl;VkDescriptorSet set=mc7_tp_set;void *ptr=(void *)mc7_tp_ptr;
    VkPhysicalDeviceMemoryProperties mp;bool have=false;
    pthread_mutex_lock(&memory_lock);
    for(struct tracked_device *d=devices;d;d=d->next)if(d->device==dev){mp=d->memory;have=true;break;}
    pthread_mutex_unlock(&memory_lock);
#define TPG(type,var,name) type var=(type)vendor_device_proc(dev,name)
    TPG(PFN_vkCreateBuffer,mkbuf,"vkCreateBuffer");TPG(PFN_vkGetBufferMemoryRequirements,req,"vkGetBufferMemoryRequirements");
    TPG(PFN_vkAllocateMemory,alloc,"vkAllocateMemory");TPG(PFN_vkBindBufferMemory,bindm,"vkBindBufferMemory");
    TPG(PFN_vkMapMemory,mapm,"vkMapMemory");TPG(PFN_vkCreateBufferView,mkview,"vkCreateBufferView");
    TPG(PFN_vkCreateDescriptorSetLayout,mksl,"vkCreateDescriptorSetLayout");TPG(PFN_vkCreateDescriptorPool,mkpool,"vkCreateDescriptorPool");
    TPG(PFN_vkAllocateDescriptorSets,mkset,"vkAllocateDescriptorSets");TPG(PFN_vkUpdateDescriptorSets,upd,"vkUpdateDescriptorSets");
    TPG(PFN_vkCreatePipelineLayout,mkpl,"vkCreatePipelineLayout");TPG(PFN_vkCreateShaderModule,mksm,"vkCreateShaderModule");
    TPG(PFN_vkCreateComputePipelines,mkcp,"vkCreateComputePipelines");
    TPG(PFN_vkCmdBindPipeline,cbind,"vkCmdBindPipeline");TPG(PFN_vkCmdBindDescriptorSets,csets,"vkCmdBindDescriptorSets");
    TPG(PFN_vkCmdDispatch,cdisp,"vkCmdDispatch");TPG(PFN_vkCmdPipelineBarrier,cbar,"vkCmdPipelineBarrier");
#undef TPG
    const char *why=NULL;VkResult r=VK_SUCCESS;
    if(!have)why="device not tracked";
    else if(!mkbuf||!req||!alloc||!bindm||!mapm||!mkview||!mksl||!mkpool||!mkset||!upd||!mkpl||!mksm||!mkcp||!cbind||!csets||!cdisp||!cbar)why="entry points";
    VkBuffer buf=VK_NULL_HANDLE;VkDeviceMemory mem=VK_NULL_HANDLE;
    VkBufferView v[7]={0};VkDescriptorSetLayout sl=VK_NULL_HANDLE;VkDescriptorPool pool=VK_NULL_HANDLE;
    VkShaderModule sm=VK_NULL_HANDLE;
    if(pipe){
        memcpy(ptr,mc7_tp_in,sizeof(mc7_tp_in));memcpy((char *)ptr+128,mc7_tp_f,sizeof(mc7_tp_f));((uint32_t *)ptr)[MC7_TP_OUT+MC7_TP_ROWS*16]=0;
        goto record;
    }
    if(!why){
        VkBufferCreateInfo bci={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=MC7_TP_BYTES,
            .usage=VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            .sharingMode=VK_SHARING_MODE_EXCLUSIVE};
        if((r=mkbuf(dev,&bci,NULL,&buf)))why="buffer";
    }
    if(!why){
        VkMemoryRequirements mr;req(dev,buf,&mr);uint32_t type=UINT32_MAX;
        VkMemoryPropertyFlags need=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((mr.memoryTypeBits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&need)==need){type=i;break;}
        VkMemoryAllocateInfo mai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=type};
        if(type==UINT32_MAX)why="memory type";
        else if((r=alloc(dev,&mai,NULL,&mem))||(r=bindm(dev,buf,mem,0))||(r=mapm(dev,mem,0,VK_WHOLE_SIZE,0,&ptr))||!ptr)why="memory";
    }
    if(!why){
        memset(ptr,0xa5,MC7_TP_BYTES);memcpy(ptr,mc7_tp_in,sizeof(mc7_tp_in));memcpy((char *)ptr+128,mc7_tp_f,sizeof(mc7_tp_f));
        uint32_t *w=(uint32_t *)ptr;w[MC7_TP_OUT+MC7_TP_ROWS*16]=0;
        static const struct { VkFormat f; VkDeviceSize off; } vv[7]={
            {VK_FORMAT_R32_SFLOAT,0},{VK_FORMAT_R32_UINT,0},{VK_FORMAT_R32G32B32A32_SFLOAT,0},
            {VK_FORMAT_R32_SFLOAT,4096},{VK_FORMAT_R32_UINT,4352},{VK_FORMAT_R32_UINT,4608},{VK_FORMAT_R32_SFLOAT,4864}};
        for(int i=0;i<7&&!why;i++){
            VkBufferViewCreateInfo vci={.sType=VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO,.buffer=buf,.format=vv[i].f,.offset=vv[i].off,.range=64};
            if((r=mkview(dev,&vci,NULL,&v[i])))why="view";
        }
    }
    if(!why){
        VkDescriptorSetLayoutBinding b[10];
        for(uint32_t i=0;i<10;i++)b[i]=(VkDescriptorSetLayoutBinding){.binding=i,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT,
            .descriptorType=i<5?VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:i==5?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER};
        VkDescriptorSetLayoutCreateInfo lci={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=10,.pBindings=b};
        VkDescriptorPoolSize ps[3]={{VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,5},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,4}};
        VkDescriptorPoolCreateInfo pci={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=3,.pPoolSizes=ps};
        if((r=mksl(dev,&lci,NULL,&sl)))why="set layout";
        else if((r=mkpool(dev,&pci,NULL,&pool)))why="pool";
        else{
            VkDescriptorSetAllocateInfo sai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&sl};
            if((r=mkset(dev,&sai,&set)))why="set";
        }
    }
    if(!why){
        /* bindings 0..4 read the input (R32F, R32F, R32UI, R32UI, RGBA32F);
         * 6..8 are the store targets (R32F, R32UI, R32UI) */
        const VkBufferView bv[10]={v[0],v[0],v[1],v[1],v[2],VK_NULL_HANDLE,v[3],v[4],v[5],v[6]};
        VkDescriptorBufferInfo sbi={.buffer=buf,.offset=0,.range=MC7_TP_BYTES};
        VkWriteDescriptorSet wr[10];
        for(uint32_t i=0;i<10;i++){
            wr[i]=(VkWriteDescriptorSet){.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=i,.descriptorCount=1,
                .descriptorType=i<5?VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:i==5?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER};
            if(i==5)wr[i].pBufferInfo=&sbi;else wr[i].pTexelBufferView=&bv[i];
        }
        upd(dev,10,wr,0,NULL);
        VkPipelineLayoutCreateInfo plci={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl};
        VkShaderModuleCreateInfo smci={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof(mc7_tp_spv),.pCode=mc7_tp_spv};
        if((r=mkpl(dev,&plci,NULL,&pl)))why="pipeline layout";
        else if((r=mksm(dev,&smci,NULL,&sm)))why="shader";
        else{
            VkComputePipelineCreateInfo cci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
                .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=sm,.pName="main"},.layout=pl};
            if((r=mkcp(dev,VK_NULL_HANDLE,1,&cci,NULL,&pipe)))why="pipeline";
        }
    }
    if(why){LOGI("P41 texel probe not run: %s (%d)",why,r);atomic_store(&mc7_tp_state,3);return;}
    /* (the objects live for the process: one probe) */
    mc7_tp_pipe=pipe;mc7_tp_pl=pl;mc7_tp_set=set;
record:;
    VkMemoryBarrier before={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,.dstAccessMask=VK_ACCESS_SHADER_READ_BIT};
    cbar(cb,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    cbind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);
    csets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,NULL);
    cdisp(cb,1,1,1);
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    cbar(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    mc7_tp_ptr=(volatile uint32_t *)ptr;mc7_tp_dev=dev;
    atomic_store(&mc7_tp_state,2);
    LOGI("P41 texel probe recorded into the host's first command buffer (MC7_TEXEL_PROBE=0 off)");
}
