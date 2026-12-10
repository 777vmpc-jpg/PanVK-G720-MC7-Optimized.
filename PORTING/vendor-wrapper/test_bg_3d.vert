#version 450
// P62 test (test_bg_lvp.c): 3D with a vertex attribute and a computed w: left as drawn
layout(location = 0) in vec4 a;
layout(push_constant) uniform P { mat4 m; } pc;
void main() { gl_Position = pc.m * a; }
