#version 450
#ifdef HELD
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
layout(buffer_reference,std430,buffer_reference_align=16) readonly buffer State { vec4 v; };
layout(constant_id=2) const uint LOW=0u;    // the address, written in the words
layout(constant_id=3) const uint HIGH=0u;
#endif
// P106 (118.40.185): the host's covering triangle, which also measures the picture it is about to put on the screen.
// Stands for the host's fsr.vert (SGSR 1, FSR 1, CRT) and, with -DTURNED, its rot.vert (turned copy, overlay). The position and uv are
// the host's; `level` tells the pixel shader (mc7_p103_present.h) how far to hold the picture back: 1 = as it is, down to FLOOR.
// 48 x 27 points of the finished picture (screen values), read once per corner. Never brighter than the game made it.
// 188: the level is held. Measured afresh each frame it followed stripes, players and lines passing the points: 1.1 to 1.6 % of light
// from one frame to the next, a shimmer on the pitch and on the score. The pixel shader (it may store on this GPU, the vertex stage may not)
// leaves `level` in 16 bytes of the driver's, read here for the next picture.
// 189: 188 moved it at most 0.007 a picture inside a shot and knew a cut by one mean, which missed half of them or more: after a cut, or when
// the game's own light changed, the picture stood up to a third too bright and came down over a second. Now a small difference (the tremble)
// is let be and a large one is followed at once, so no cut has to be known for the level; six parts of the picture tell a cut for the kind.
// gl_InstanceIndex, which the driver sets and the host has at 0: 1 = replay, cutscene or close shot (SCENE). It takes effect at a cut and
// inside a shot comes over 45 pictures, so that a shot whose kind comes and goes does not pulse.
layout(set=0,binding=0) uniform sampler2D picture;
layout(location=7) flat out vec4 level;   // the level; twice the pictures since the last cut plus the kind, 0 to 1; six parts' means, three to a number
#ifdef TURNED
layout(push_constant) uniform P { vec4 m; vec2 t; } pc;
layout(location=0) out vec2 uv;
#endif
const vec3 Y=vec3(0.2126,0.7152,0.0722);
layout(constant_id=0) const float TONE=1.0;   // the defaults are overwritten in the words: MC7_FC_LEVEL / 100
layout(constant_id=1) const float SCENE=1.0;  // MC7_FC_SCENE / 100, of TONE
const float PITCH=0.135,WHOLE=0.150;    // light: what the pitch, and a picture without one, may have at most (the play camera: 0.14 to 0.16)
const float FLOOR=0.45;
const float CUT=0.025,CUT_KIND=0.015;   // of the scale, the six parts from one picture to the next; the second when another kind is due
const float STILL=0.015,QUICK=15.0;     // the difference let be; how soon the rest of it is followed: 1/15 more, at once
vec3 parts(float v){ return vec3(mod(v,256.0),mod(floor(v/256.0),256.0),floor(v/65536.0)); }
float pack(vec3 v){ return dot(floor(clamp(v,0.0,1.0)*255.0+0.5),vec3(1.0,256.0,65536.0)); }
vec3 light(vec3 c){ return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),greaterThan(c,vec3(0.04045))); }
// The s for which s*s*l/(1+(s-1)*l), the pixel shader's tone, takes the screen value of light m to that of light t; white ends at s
float hold(float m,float t){
  if(!(m>t))return 1.0;
  float M=pow(m,1.0/2.2),T=pow(t,1.0/2.2);
  return (T*M+sqrt(T*T*M*M+4.0*M*T*(1.0-M)))/(2.0*M);
}
void main(){
  vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
  gl_Position=vec4(p*2.0-1.0,0.0,1.0);
#ifdef TURNED
  uv=vec2(dot(pc.m.xy,p),dot(pc.m.zw,p))+pc.t;
#endif
  float all=0.0,pitch=0.0,weight=0.0;vec3 top=vec3(0.0),low=vec3(0.0);
  for(int y=0;y<27;y++)for(int x=0;x<48;x++){
    vec3 c=light(clamp(textureLod(picture,(vec2(x,y)+0.5)/vec2(48.0,27.0),0.0).xyz,0.0,1.0));
    float l=dot(c,Y),gr=c.y/max(c.x,1e-4),bg=c.z/max(c.y,1e-4);
    // grass: green over red, little blue; not pure green, not as bright as a lit board
    float k=smoothstep(1.08,1.3,gr)*(1.0-smoothstep(2.2,3.0,gr))*(1.0-smoothstep(0.36,0.5,bg))*smoothstep(0.004,0.012,l)*(1.0-smoothstep(0.55,0.7,l));
    all+=min(l,0.6); pitch+=k*l; weight+=k;
    vec3 at=sqrt(l)*vec3(equal(ivec3(x/16),ivec3(0,1,2)));if(y<14)top+=at;else low+=at;
  }
  all/=1296.0; pitch/=max(weight,1e-3);
  float share=smoothstep(0.06,0.3,weight/1296.0),kind=gl_InstanceIndex==1?1.0:0.0,age=0.0;
  float a=pack(top/224.0),b=pack(low/208.0);
#ifdef HELD
  vec4 was=State(uvec2(LOW,HIGH)).v;
  bool late=false,have=was.x>=FLOOR&&was.x<=1.0&&was.y>=0.0&&was.y<=2001.0;      // false for not a number
  if(have){
    float last=floor(was.y*0.5),old=clamp(was.y-2.0*last,0.0,1.0);
    vec3 d=abs(parts(a)-parts(was.z))+abs(parts(b)-parts(was.w));
    if((d.x+d.y+d.z)/1530.0<=(old==kind?CUT:CUT_KIND)){               // the same shot
      age=min(last+1.0,1000.0);
      if(age>=5.0)kind=clamp(kind,old-1.0/45.0,old+1.0/45.0);
      else late=kind!=old;                                            // the kind can come a picture or two after the cut
    }
  }
#endif
  // exact beside the count of pictures in one number
  kind=min(floor(kind*1024.0+0.5)/1024.0,1.0);
  float tone=TONE*mix(1.0,SCENE,kind);
  float now=clamp(mix(hold(all,WHOLE*tone),hold(pitch,PITCH*tone),share),FLOOR,1.0),to=now;
#ifdef HELD
  if(have&&age>0.0&&!late){
    float d=now-was.x,x=max(abs(d)-STILL,0.0);
    to=clamp(was.x+0.03*d+sign(d)*x*min(1.0,x*QUICK),FLOOR,1.0);
  }
#endif
  level=vec4(to,2.0*age+kind,a,b);
}
