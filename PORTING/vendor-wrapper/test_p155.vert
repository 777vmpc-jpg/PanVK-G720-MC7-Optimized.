#version 450
// P155: a vertex moved by its bones the way the host's translator writes it down: one `if` for every instruction that may be switched off, and the switch in two spellings,
// (flags & 0xE0000) >> 17 <= 1 and the low half of a word that holds either half(-1.0) or 0. FEW: too few ifs. LOOP, WRITES: what must stay as it is.
layout(std140,set=0,binding=0) uniform C { vec4 c[16]; };
layout(std140,set=0,binding=1) uniform H { vec4 h[8]; };
layout(std430,set=0,binding=2) readonly buffer M { vec4 m[]; };
layout(std430,set=0,binding=3) readonly buffer F { uint fl[]; };
layout(set=0,binding=4) uniform sampler3D t;
#ifdef WRITES
layout(std430,set=0,binding=5) buffer W { uint wr[]; };
#endif
layout(location=0) in vec4 p;
layout(location=1) in vec4 w;
layout(location=2) in ivec4 b;
layout(location=0) out vec4 o0;
layout(location=1) out vec4 o1;
layout(location=2) out vec4 o2;
invariant gl_Position;
#define A(DO) if(a){DO;}
#define N(DO) if(unpackHalf2x16(s).x==0.0){DO;}
#define N2(DO) if(unpackHalf2x16(s2).x==0.0){DO;}
void main(){
  const uint f=fl[gl_InstanceIndex*2+1];const int at=int(fl[gl_InstanceIndex*2]);
  const bool a=((f&0xE0000u)>>17)<=1u,k=(f&0x100u)!=0u,q=(f&0x200u)!=0u;
  uint s=(f>>16)<<16;if(a)s=packHalf2x16(vec2(-1.0,c[1].x));
  const uint s2=(a?0xbc00u:0u)|(s<<16);
  vec4 x=vec4(0),y=vec4(0),z=vec4(0);vec4 r;float e=0.0,g=0.0;int j=0;vec4 u;
#ifndef FEW
  A(j=b.x*3+at) A(x=m[j]*w.x) A(y=m[j+1]*w.x) A(z=m[j+2]*w.x)
  N(j=b.x*4+at) N(x=m[j]) N2(y=m[j+1]) N(z=m[j+2])
  A(j=b.y*3+at) A(x+=m[j]*w.y) A(y+=m[j+1]*w.y) A(z+=m[j+2]*w.y)
  N(e=dot(x,p)) N2(g=dot(y,p)) N(x*=2.0) N(y=y.yxzw)
  A(j=b.z*3+at) A(x+=m[j]*w.z) A(y+=m[j+1]*w.z) A(z+=m[j+2]*w.z)
  N(x.w=e) N2(y.w+=g) N(z.x=e*g) N(z.yz=x.wy)
  A(j=b.w*3+at) A(x+=m[j]*w.w) A(y+=m[j+1]*w.w) A(z+=m[j+2]*w.w)
  A(x.xyz*=c[8].xyz) A(y.xyz*=c[8].xyz) A(z.xyz*=c[8].xyz) N(x.xyz+=c[9].xyz) N2(y.xyz+=c[9].xyz) N(z.xyz+=c[9].xyz)
  if(k)e=m[at+7].x;                                   // the same place, under one condition or the other: read under neither alone
  if(q)g=m[at+7].x*3.0;
#endif
  if(k){if(q)r=textureLod(t,x.xyz,0.0);else r=h[1];}  // nested, and a texture
  if(k)u=m[at+9];                                     // never given a value otherwise, and asked for only under the same condition
  o0=k?r*u:vec4(e,g,x.xy);
#ifdef LOOP
  for(int i=0;i<b.x;i++)x+=c[i&15];
#endif
#ifdef WRITES
  wr[gl_VertexIndex]=f;
#endif
  const vec4 P=vec4(dot(x,p),dot(y,p),dot(z,p),1.0);
  gl_Position=vec4(dot(c[2],P),dot(c[3],P),dot(c[4],P),dot(c[5],P));
  o1.xy=P.xy+h[int(f&7u)].xy;o1.z=a?x.x:y.y;o1.w=1.0;
  o2=vec4(isnan(x.x)?1.0:x.x,abs(y.y),min(z.z,c[6].x),float(j));
}
