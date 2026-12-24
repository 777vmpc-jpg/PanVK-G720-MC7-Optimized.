#version 460
layout(location=0) out vec4 o;
void main(){vec2 p=vec2(gl_VertexIndex<<1&2,gl_VertexIndex&2);o=vec4(p,0,1);gl_Position=vec4(p*2-1,0,1);}
