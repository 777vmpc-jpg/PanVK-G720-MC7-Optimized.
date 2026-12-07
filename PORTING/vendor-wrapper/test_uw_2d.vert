#version 450
// 2D with vertex attributes, as the host's translations store it: w stays 1
layout(location = 0) in vec4 a;
layout(location = 1) in vec2 uv;
layout(location = 0) out vec2 o;
void main() {
    o = uv;
    gl_Position.x = 0.0; gl_Position.y = 0.0; gl_Position.z = 0.0; gl_Position.w = 1.0;
    gl_Position.x = a.x; gl_Position.y = a.y; gl_Position.z = a.z;
}
