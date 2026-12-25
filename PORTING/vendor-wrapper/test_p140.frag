#version 450
// P140: buffers read as the host writes it down, one value at a time, each at an address worked out from bytes.
//   C a constant buffer (floats, four to a vec4), read at a place that depends on the object;
//   R records of 292 bytes, V of 64, W of 48: storage buffers of 32-bit values. The game's buffer begins at b (c[5].x, c[6].x), the host binds it at b & -64.
// WRITE: the same with writes between the reads. LOOP: places that move with a loop.
layout(std140,set=0,binding=0) uniform C { vec4 c[256]; };
layout(std430,set=0,binding=1) readonly buffer R { uint r[]; };
layout(std430,set=0,binding=2) buffer V { uint v[]; };
layout(std430,set=0,binding=3) readonly buffer W { float w[]; };
layout(location=0) flat in uint id;layout(location=1) in vec2 uv;layout(location=0) out vec4 o;layout(location=1) out vec4 p;
#define B1 floatBitsToUint(c[5][0])
#define B2 floatBitsToUint(c[6][0])
#define AT(b,size,e,k) (((e)*size+k+b-(b&0xffffffc0u))>>2)
#define F(x) uintBitsToFloat(x)
#define REC(k) F(r[AT(B1,292u,id,k)])
#define VEC(k) F(v[AT(B2,64u,(id+PIXEL),k)])
#define TAB(k) w[AT(B2,48u,id,k)]
#define CB(k,n) c[(((id*48u+k)>>2)+n)>>2][(((id*48u+k)>>2)+n)&3u]
#ifdef WRITE
#define PIXEL (4u*(uint(gl_FragCoord.x)+64u*uint(gl_FragCoord.y)))
#else
#define PIXEL 0u
#endif
void main(){
  vec3 a=vec3(REC(16u),REC(20u),REC(24u))*uv.x+vec3(REC(144u),REC(148u),REC(152u));          // two vec4s of the record, three values of each
  a+=REC(284u)*0.5+REC(288u);                                                                 // the record's end: past its last whole vec4, read as before
  vec4 m=vec4(CB(512u,0u),CB(512u,1u),CB(512u,2u),CB(512u,3u))*uv.y+vec4(CB(528u,1u),CB(528u,2u),CB(1024u,0u),CB(1028u,0u));
  vec4 t=vec4(VEC(0u),VEC(4u),VEC(8u),VEC(12u))+vec4(VEC(52u),VEC(60u),TAB(0u),TAB(4u));
#ifdef WRITE
  v[AT(B2,64u,(id+PIXEL),4u)]=floatBitsToUint(uv.x*3.0);                                      // one of the values read above
  t+=vec4(VEC(0u),VEC(4u),VEC(8u),VEC(12u));
  v[AT(B2,64u,(id+PIXEL),60u)]=floatBitsToUint(uv.y);
  t.y+=VEC(52u)+VEC(60u);
#endif
  if(uv.x>0.4){                                                                               // read again where the first read has always been
    a.x+=REC(20u)*REC(28u);m.y-=CB(512u,1u);
    if(uv.y>0.5)a.yz*=vec2(REC(80u),REC(88u));                                                // and where it may not have been
  }
  a.z+=REC(84u)+REC(88u);
#ifdef LOOP
  for(uint i=0u;i<3u;i++){const uint e=id+i;t.xyz+=vec3(F(r[AT(B1,292u,e,32u)]),F(r[AT(B1,292u,e,36u)]),F(r[AT(B1,292u,e,44u)]));if(t.x>uv.y*4.0)break;t.w+=F(r[AT(B1,292u,e,40u)]);}
#endif
  o=vec4(a,1.0)+t;p=m;
}
