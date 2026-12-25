#version 450
// P163's own shader: what the host's translator writes for a fetch by pixel, in a loop over lights and in a loop that looks for a cascade. OTHER: a buffer of the same name whose floats begin elsewhere
#ifdef OTHER
layout(set=0,binding=0,std140) uniform Support{uint alpha_ref;uvec4 words[3];float scale[73];} support_buffer;
#else
layout(set=0,binding=0,std140) uniform Support{uint alpha_ref;uvec4 words[7];vec4 a[2];vec4 b;vec4 c;float scale[73];} support_buffer;
#endif
layout(set=0,binding=1,std430) readonly buffer S{float v[];} s;
layout(set=0,binding=2,std430) buffer V{float v[];} o;
layout(set=0,binding=3,std430) readonly buffer L{vec4 v[];} l;
layout(location=0) flat in uint id;layout(location=1) in vec2 uv;layout(location=0) out vec4 c0;layout(location=1) out vec4 c1;
int by(int at,int k,int y){
  k++;
  if(support_buffer.scale[k]==1.0)return at;
  if(support_buffer.scale[k]<0.0){float m=-support_buffer.scale[k];return int(float(at)*m+mod(y!=0?gl_FragCoord.y:gl_FragCoord.x,m));}
  return int(float(at)*support_buffer.scale[k]);
}
float fetch(int x,int y,int k){return s.v[(by(x,k,0)&255)+256*(by(y,k,1)&255)];}
void main(){
  vec3 p=vec3(uv,fract(uv.x*3.0+uv.y)),n=normalize(p-0.4),sum=vec3(0);const uint many=uint(abs(l.v[id].x)*9.0);
  int cascade=-1;for(int i=0;i<5;i++){vec3 q=p*l.v[8+i].xyz+l.v[16+i].xyz;if(all(greaterThan(q,vec3(-.3)))&&all(lessThan(q,vec3(1.1)))){cascade=i;break;}}
  if(cascade>=0)sum+=fetch(int(p.x*200.0)+cascade,int(p.y*200.0),2)*0.25;
  for(uint i=0u;i<many;i++){vec4 a=l.v[32u+i];float d=dot(n,a.xyz-p);if(d<=0.0)continue;sum+=a.www*d*fetch(int(i)*7+int(p.x*99.0),int(p.z*77.0),int(i&3u))/(1.0+d*d);}
  c0=vec4(sum,float(cascade));c1=vec4(gl_FragCoord.xy/support_buffer.scale[0],n.xy);if(id==1u&&gl_FragCoord.x<9.0)o.v[int(gl_FragCoord.y)]=sum.x;
  if(uintBitsToFloat(support_buffer.alpha_ref)>1e9)discard;
}
