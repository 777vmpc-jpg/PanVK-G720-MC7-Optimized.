#version 450
layout(location=0) out float exposure;
void main() {
    // Known nonfinite bits, no division-by-zero constant folding.
    uint bits = gl_FragCoord.x < 128.0 ? 0x3e800000u : gl_FragCoord.x < 192.0 ? 0x7fc00000u : gl_FragCoord.x < 224.0 ? 0x7f800000u : 0xff800000u;
    exposure = uintBitsToFloat(bits);
}
