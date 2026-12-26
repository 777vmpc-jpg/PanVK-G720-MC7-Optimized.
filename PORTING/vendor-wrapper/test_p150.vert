#version 450
// P150: a leaning post some two and a half of the map's 1024 texels wide (instance 0), or one triangle over all of it (1)
layout(location=0) out vec2 uv;
void main(){
  if(gl_InstanceIndex==1){uv=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);gl_Position=vec4(uv*2.0-1.0,0.0,1.0);return;}
  vec2 q=vec2(gl_VertexIndex&1,gl_VertexIndex>>1);float x=0.40+0.10*q.y+(q.x-0.5)*2.5/1024.0;uv=q;gl_Position=vec4(vec2(x,q.y)*2.0-1.0,0.25,1.0);
}
