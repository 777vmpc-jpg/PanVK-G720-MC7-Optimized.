#version 450
layout(location=0) in vec4 v;
layout(location=0) out vec4 c0;
layout(location=1) out float c1;
layout(location=2) out vec2 c2;
void main(){
    c0=vec4(inversesqrt(v.x),log2(v.y),v.z/v.w,1.0);
    c0.y=sqrt(v.y);
    c1=v.x/v.y;
    c2=normalize(v.zw);
}
