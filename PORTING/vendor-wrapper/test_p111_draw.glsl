#version 460
// SPDX-License-Identifier: GPL-3.0-or-later
// The shaders of test_p111_overlap.c: V 0 plain, 1 reads an image, 2 writes memory, 3 reads the pool (set 1); F 0 an image, 1 memory too; C reads one image and writes another.
#extension GL_EXT_samplerless_texture_functions:require
layout(set=0,binding=0) uniform U{vec4 rect;vec4 col;uvec4 n;};
#if defined(V)
layout(location=0) out vec4 o;
#if V==1
layout(set=0,binding=1) uniform texture2D t;
#elif V==2
layout(set=0,binding=2) buffer B{uint w[];};
#elif V==3
layout(set=1,binding=0) uniform texture2D t[1];
#endif
void main(){
    vec2 p=vec2(gl_VertexIndex&1,gl_VertexIndex>>1&1);
    gl_Position=vec4(mix(rect.xy,rect.zw,p),float(n.y)/16.,1);o=col;
#if V==1
    o=fract(o+texelFetch(t,ivec2(p*37)+3,0));
#elif V==2
    w[gl_VertexIndex]=n.x*7u+uint(gl_VertexIndex);
#elif V==3
    o=fract(o+texelFetch(t[0],ivec2(p*29)+5,0).zyxw);
#endif
}
#elif defined(F)
layout(location=0) in vec4 i;layout(location=0) out vec4 a;layout(location=1) out vec4 b;
layout(set=0,binding=256) uniform texture2D t;
#if F==1
layout(set=0,binding=257) readonly buffer B{uint w[];};
#endif
void main(){
    vec4 v=texelFetch(t,ivec2(gl_FragCoord.yx),0);
#if F==1
    v+=float(w[uint(gl_FragCoord.x)&3u]&255u)/255.;
#endif
    a=fract(i+v*.5);b=fract(i.wzyx+v);
}
#else
layout(local_size_x=8,local_size_y=8) in;
layout(set=0,binding=1) uniform texture2D t;layout(set=0,binding=2,rgba8) uniform writeonly image2D d;
void main(){ivec2 p=ivec2(gl_GlobalInvocationID.xy);imageStore(d,p,fract(texelFetch(t,p.yx,0)+col));}
#endif
