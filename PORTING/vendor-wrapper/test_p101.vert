#version 450
// A triangle over the frame, as the game shows its finished scene, with the picture coordinate of each corner.
layout(location=0) out vec2 at;
void main(){ vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2); at=p; gl_Position=vec4(p*2.0-1.0,0.0,1.0); }
