#version 450
// P166: a pixel shader with the host's alpha test at the end; BIG: a material of the size of the game's; DROPS: a drop of the material's own before the test
layout(location=0) in vec2 uv;layout(location=0) out vec4 o;layout(set=0,binding=1) uniform sampler2D t;
#define A(x) c=c*1.01+sin(c.yzwx+uv.xyxy*float(x));c+=texture(t,c.xy)*c.w;
#define B(x) A(x)A(x+1)A(x+2)A(x+3)A(x+4)A(x+5)A(x+6)A(x+7)
void main(){
#ifdef DROPS
  if(uv.y<0.25)discard;
#endif
  vec4 c=vec4(uv,0.5,uv.x);
#ifdef BIG
  B(1)B(9)B(17)B(25)B(33)B(41)B(49)B(57)B(65)B(73)B(81)B(89)
#endif
  o=c;if(!(o.w>=0.5))discard;
}
