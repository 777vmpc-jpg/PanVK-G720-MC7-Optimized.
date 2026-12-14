#version 450
layout(location=0) in vec4 v;
layout(location=1) flat in int k;
layout(location=0) out vec4 c0;
void main(){
    vec4 a=max(v,vec4(0.0));
    float b=min(v.x,v.y);
    vec3 c=clamp(v.xyz,0.0,1.0);
    float d=isnan(v.w)?0.0:v.w;
    int e=max(k,0);
    c0=vec4(a.x+b,c.y,c.z+d,float(e));
}
