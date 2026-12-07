#version 450
// a pass that rebuilds a position from the pixel: NDC x from gl_FragCoord.x into a matrix
layout(location = 0) out vec4 c;
layout(set = 0, binding = 0) uniform U { vec4 m0, m1; float invw; } u;
void main() {
    float ndc = fma(gl_FragCoord.x * u.invw, 2.0, -1.0);
    c = vec4(fma(ndc, u.m0.x, u.m0.w), fma(ndc, u.m1.x, u.m1.w), 0.0, 1.0);
}
