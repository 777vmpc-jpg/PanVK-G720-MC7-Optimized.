#version 450
// 3D without vertex attributes: vertices pulled from a buffer, w from the projection
layout(set = 0, binding = 0) readonly buffer V { vec4 p[]; } v;
layout(set = 0, binding = 1) uniform U { mat4 mvp; } u;
void main() { vec4 q = u.mvp * v.p[gl_VertexIndex]; gl_Position.x = q.x; gl_Position.y = q.y; gl_Position.z = q.z; gl_Position.w = q.w; }
