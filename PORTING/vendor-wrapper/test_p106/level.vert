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
// leaves `level` in 16 bytes of the driver's, read here for the next picture. A cut, a jump of what was measured, takes the new
// level at once; inside a shot it stays unless the picture moves away from it, and then goes slowly.
// gl_InstanceIndex, which the driver sets and the host has at 0: 1 = replay, cutscene or close shot (SCENE).
layout(set=0,binding=0) uniform sampler2D picture;
layout(location=7) flat out vec4 level;   // the level; the screen value measured; pictures since the last cut; the level measured
#ifdef TURNED
layout(push_constant) uniform P { vec4 m; vec2 t; } pc;
layout(location=0) out vec2 uv;
#endif
const vec3 Y=vec3(0.2126,0.7152,0.0722);
layout(constant_id=0) const float TONE=1.0;   // the defaults are overwritten in the words: MC7_FC_LEVEL / 100
layout(constant_id=1) const float SCENE=1.0;  // MC7_FC_SCENE / 100, of TONE
const float PITCH=0.135,WHOLE=0.150;    // light: what the pitch, and a picture without one, may have at most (the play camera: 0.14 to 0.16)
const float FLOOR=0.45;
const float CUT=0.045;                  // of the screen's scale, from one picture to the next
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
  float all=0.0,pitch=0.0,weight=0.0;
  for(int y=0;y<27;y++)for(int x=0;x<48;x++){
    vec3 c=light(clamp(textureLod(picture,(vec2(x,y)+0.5)/vec2(48.0,27.0),0.0).xyz,0.0,1.0));
    float l=dot(c,Y),gr=c.y/max(c.x,1e-4),bg=c.z/max(c.y,1e-4);
    // grass: green over red, little blue; not pure green, not as bright as a lit board
    float k=smoothstep(1.08,1.3,gr)*(1.0-smoothstep(2.2,3.0,gr))*(1.0-smoothstep(0.36,0.5,bg))*smoothstep(0.004,0.012,l)*(1.0-smoothstep(0.55,0.7,l));
    all+=min(l,0.6); pitch+=k*l; weight+=k;
  }
  all/=1296.0; pitch/=max(weight,1e-3);
  float tone=TONE*(gl_InstanceIndex==1?SCENE:1.0),share=smoothstep(0.06,0.3,weight/1296.0);
  float now=clamp(mix(hold(all,WHOLE*tone),hold(pitch,PITCH*tone),share),FLOOR,1.0),seen=pow(mix(all,pitch,share),1.0/2.2);
  level=vec4(now,seen,0.0,now);
#ifdef HELD
  vec4 was=State(uvec2(LOW,HIGH)).v;
  if(was.x>=FLOOR&&was.x<=1.0&&abs(seen-was.y)<=CUT&&was.z>=0.0){     // the same shot; false for not a number
    float d=now-was.x,age=min(was.z+1.0,1000.0);
    // the kind of the shot can come a picture or two after the cut
    float to=age<5.0?(abs(d)>0.03?now:was.x):was.x+0.01*d+sign(d)*min(max(abs(d)-0.04,0.0),0.006);
    level=vec4(clamp(to,FLOOR,1.0),seen,age,now);
  }
#endif
}
