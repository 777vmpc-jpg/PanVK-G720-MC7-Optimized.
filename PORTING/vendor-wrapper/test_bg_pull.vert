#version 450
// P62 test (test_bg_lvp.c): projected, vertices pulled from push constants (w from memory)
layout(push_constant) uniform P { vec4 p[6]; } pc;
void main() { vec4 q = pc.p[gl_VertexIndex]; gl_Position = q; }
