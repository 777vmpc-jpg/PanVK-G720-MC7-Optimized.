#version 450
layout(location=0) in vec4 v;
layout(location=0) out vec4 c0;
layout(location=1) out float c1;
layout(location=2) out vec2 c2;
void main(){
    c0=vec4(inversesqrt(v.x),log2(v.y),v.z/v.w,1.0);
    if(v.x>0.5){c1=v.x/v.y;return;}
    for(int i=0;i<4;i++){if(v[i]<0.0){c1=0.0;return;}}
    c1=sqrt(v.y);
    gl_FragDepth=v.w;
}
