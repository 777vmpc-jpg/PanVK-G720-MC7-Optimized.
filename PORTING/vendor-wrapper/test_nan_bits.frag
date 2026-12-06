#version 450
layout(location=0) in vec4 v;
layout(location=0) out vec4 c0;
void main(){
    vec2 t=mix(v.xy,vec2(0.0),isnan(v.xy));
    float s=isinf(v.z)?1.0:v.z;
    bvec4 n=isnan(v);
    c0=vec4(t,s,any(n)?0.0:v.w);
}
