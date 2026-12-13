#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile real SPIR-V and validate both paths, including storage-only FP16."""
import os
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parent
def check(*args, src=None):
    return run(args, check=True, text=True, input=src, capture_output=False if not src else True).stdout

def exercise(target, types, lanes):
    shader = '''#version 450
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
#extension GL_EXT_shader_16bit_storage : require
layout(location=0) in vec4 value;
'''
    for i, ty in enumerate(types):
        shader += f'layout(location={i}) out {ty} out{i};\n'
    shader += 'void main(){'
    for i, ty in enumerate(types):
        channels = int(ty[-1]) if "vec" in ty else 1
        shader += f'out{i}={ty}(value.{"xyzw"[:channels]});'
    shader += '}'
    check('glslangValidator','--stdin','-V','--target-env',target,'-S','frag','-o',orig,src=shader)
    check('spirv-val','--target-env',target,orig)
    bits.unlink(missing_ok=True)
    check(test, orig, str(len(types)),str(lanes),hold,guard,bits)
    for spv in (hold,guard,bits):
        if spv.exists():
            check('spirv-val','--target-env',target,spv)
    for spv in (guard,hold):
        asm=run(['spirv-dis',spv],capture_output=True,text=True,check=True).stdout
        assert asm.count('OpIsInf ')==len(types) and asm.count('OpIsNan ')==len(types)
        assert 'OpFClamp' not in asm
        assert ('OpKill' in asm or 'OpTerminateInvocation' in asm)==(spv==hold)
        if spv==guard:
            assert asm.count('OpSelect ')==len(types)
        before=run(['spirv-dis',orig],capture_output=True,text=True,check=True).stdout
        assert [l for l in asm.splitlines() if 'OpCapability' in l]==[l for l in before.splitlines() if 'OpCapability' in l]
    assert bits.exists()
    integer=run(['spirv-dis',bits],capture_output=True,text=True,check=True).stdout
    assert 'OpIsInf ' not in integer and 'OpIsNan ' not in integer

with TemporaryDirectory() as folder:
    test,orig,hold,guard,bits=[Path(folder)/name for name in ('check','in.spv','hold.spv','guard.spv','bits.spv')]
    check(os.getenv('CC','cc'),'-std=c11','-Wall','-Wextra','-Werror','-O2',root/'test_hdr_outputs.c','-o',test)
    for target in ('vulkan1.1','vulkan1.3'):
        for ty in ('float16_t','f16vec2','f16vec3','f16vec4','float','vec2','vec3','vec4'):
            exercise(target,[ty],0)
        exercise(target,['f16vec4','vec4'],0)
        for ty in ('f16vec4','vec4'):
            for lanes in (1,2,3,4):
                exercise(target,[ty],lanes)
        print(target,'17 shader cases validated')
