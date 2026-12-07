#version 450
layout(location = 0) out vec4 c;
layout(set = 0, binding = 0) uniform U { vec4 m0, m1; float invw; } u;
void main() {
    precise float scaled = gl_FragCoord.x * u.invw * 2.0;
    precise float ndc = scaled - 1.0;
    c = vec4(fma(ndc, u.m0.x, u.m0.w), fma(ndc, u.m1.x, u.m1.w), 0.0, 1.0);
}
