#version 450
// P151: people in the stands (CROWD: one instance each, read from a buffer texture as the host makes it of an image) and, without a define, a player
layout(set=0,binding=0) uniform sampler2D rows;layout(location=0) in vec4 at;
vec4 fetch(int i){return texelFetch(rows,ivec2(i&0x3fff,i>>14),0);}
void main(){
#if defined(CROWD)
  gl_Position=at+fetch(gl_InstanceIndex*2+1);
#elif defined(INSTANCED)
  gl_Position=at+vec4(float(gl_InstanceIndex));
#else
  gl_Position=at+fetch(gl_VertexIndex*3);
#endif
}
