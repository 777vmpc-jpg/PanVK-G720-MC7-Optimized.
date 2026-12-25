#version 450
// P138: pixels that read textures at places with the host's test in front (a value that is not a number becomes 0), and one test the light needs.
layout(set=0,binding=0) uniform sampler2D a;layout(set=0,binding=1) uniform sampler2DShadow d;
layout(push_constant) uniform P { float z; } pc;layout(location=0) in vec2 uv;layout(location=0) out vec4 o;
float n(float x){return isnan(x)?0.0:x;}
void main(){
  vec2 p=vec2(n(uv.x),n(uv.y));vec2 q=mix(uv*2.0,vec2(0.0),isnan(uv*2.0));
  vec4 c=texture(a,q)+textureLod(a,mix(uv,vec2(0.0),isnan(uv)),1.0)+textureGather(a,p,1)+vec4(texture(d,mix(vec3(uv,0.5),vec3(0.0),isnan(vec3(uv,0.5)))));
  o=vec4(n(uv.x/pc.z),c.yzw);
}
