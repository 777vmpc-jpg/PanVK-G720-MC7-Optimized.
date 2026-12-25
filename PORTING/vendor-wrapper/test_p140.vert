#version 450
// P140's pictures: four squares, each its own object.
layout(location=0) flat out uint id;layout(location=1) out vec2 uv;
void main(){
  const uint q=uint(gl_VertexIndex)/6u;const vec2 k[6]=vec2[](vec2(0,0),vec2(1,0),vec2(0,1),vec2(1,0),vec2(1,1),vec2(0,1));
  const vec2 p=k[gl_VertexIndex%6];id=q;uv=p;gl_Position=vec4(vec2(q%2u,q/2u)+p-1.0,0.5,1.0);
}
