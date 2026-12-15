#version 450
layout(location=0) out vec4 exposure;
void main() {
    float r=gl_FragCoord.x<128.0 ? 2.0 : uintBitsToFloat(0x7fc00000u);
    exposure=vec4(r,-0.5,0.5,1.0);
}
