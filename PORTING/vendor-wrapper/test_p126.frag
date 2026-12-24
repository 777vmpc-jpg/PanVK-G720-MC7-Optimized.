#version 450
// SPDX-License-Identifier: GPL-3.0-or-later
// for test_p126_free_constants.c: constants by a fixed and by a computed index
layout(set=0,binding=0) uniform U{vec4 v[64];}u;
layout(location=0) out vec4 o;
void main(){o=u.v[int(gl_FragCoord.x)&63]+u.v[3];}
