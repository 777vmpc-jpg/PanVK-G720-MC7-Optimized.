#version 450
layout(location = 0) in vec3 pos;
layout(set = 0, binding = 0) uniform U { mat4 mvp; } u;
void main() { gl_Position = u.mvp * vec4(pos, 1.0); }
