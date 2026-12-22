#version 450
layout(constant_id=0) const uint use_twin=0;
layout(location=0) out vec4 color;
void main(){ color = use_twin==1 ? vec4(1,0,0,1) : vec4(0,1,0,1); }
