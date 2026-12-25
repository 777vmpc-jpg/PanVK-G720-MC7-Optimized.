#version 450
#ifdef LIGHT
#define HELD
#endif
#if defined(HELD)||defined(SEEN)
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#ifdef LIGHT
layout(buffer_reference,std430,buffer_reference_align=16) buffer State { vec4 v,w; };          // w: what the last picture asked for; the share of it that was not bright, for the log; 212: the pitch's own level; what was asked for it
#else
layout(buffer_reference,std430,buffer_reference_align=16) readonly buffer State { vec4 v,w; };
#endif
layout(constant_id=2) const uint LOW=0u;    // the address, written in the words
layout(constant_id=3) const uint HIGH=0u;
#endif
// P106 (118.40.185): the host's covering triangle, which also measures the picture it is about to put on the screen.
// Stands for the host's fsr.vert (SGSR 1, FSR 1, CRT) and, with -DTURNED, its rot.vert (turned copy, overlay). The position and uv are
// the host's; `level` tells the pixel shader (mc7_p103_present.h) how far to hold the picture back: 1 = as it is, down to FLOOR.
// 48 x 27 points of the finished picture (screen values), read once per corner. Never brighter than the game made it (199: but for a dark pitch, LIFT).
// 188: the level is held. Measured afresh each frame it followed stripes, players and lines passing the points: 1.1 to 1.6 % of light
// from one frame to the next, a shimmer on the pitch and on the score. The pixel shader (it may store on this GPU, the vertex stage may not)
// leaves `level` in 16 bytes of the driver's, read here for the next picture.
// 189: 188 moved it at most 0.007 a picture inside a shot and knew a cut by one mean, which missed half of them or more: after a cut, or when
// the game's own light changed, the picture stood up to a third too bright and came down over a second. Now a small difference (the tremble)
// is let be and a large one is followed at once, so no cut has to be known for the level; six parts of the picture tell a cut for the kind.
// 200: "followed at once" was seen: in a dissolve, a wipe or the pictures after a cut the level went up and down by a tenth, a blink. Only a cut, one
// picture unlike the last after pictures alike, takes the new level at once (SNAP); everything else comes at most STEP a picture.
// gl_InstanceIndex, which the driver sets and the host has at 0: 1 = replay, cutscene or close shot (SCENE). It takes effect at a cut and
// inside a shot comes over 45 pictures, so that a shot whose kind comes and goes does not pulse.
// 190: read one after the other by one vertex, the 1296 points kept the whole GPU waiting for about 3 ms of every picture. With -DLIGHT this
// is a compute shader, run just before the host's pass: 108 invocations read 12 points each, the first of them does the rest and leaves the
// level at State; with -DSEEN the covering triangle, which only hands that on. The sums and the filter are the same lines for all.
// 202: a picture without a pitch was judged by the mean of all its points, a sky at white and lit boards among them: the more sky, the further players and
// stands were held back (0.69 to 0.86 in the 201 video's daylight scenes, where the same faces against a stand had 1.0), and one that was dark stayed dark.
// Now by its points that are not bright alone, and to both sides, down to MID and up to DIM. Where next to nothing else is left (a white card wiped over
// the picture) the level stays as it was.
// 207 (the compute shader): STEP a picture was too slow the other way round. Fading into a corner of the pitch more than twice as bright, the level needed
// 25 pictures to come down, 0.7 s of a white blaze in the 201 video and longer the fewer pictures a second. Now a difference of more than NEAR that two pictures
// running ask for alike (SAME) is closed by half a picture when the picture is too bright (DOWN), by a smaller part when it is too dark (UP). And points of a graphic
// wiped over the picture, bright and exactly the same as the one beside them, count for nothing: only they used to swing what is measured.
// 211: a pitch may be brought up by RISE (1.3 until 210), a picture without one by RISE_PLAIN, and faster (UP 0.15 until 210). In the 210 run a corner and a replay near the goal went
// dark of a sudden and came back: white boards coming into view, the game's own exposure went down for them, and what was missing was 1.38 to 1.46.
// 212: a pitch the game puts on the screen near white was not taken for a pitch any more ("not as bright as a lit board"): in a replay of the 211 run it had 0.74 of light, five times
// play's, on a fifth of the picture, and the level stayed at 1.0, judged by the dark stand. Bright green now counts too, from a share of the picture on that no board has (BOARD).
// And the compute shader keeps two levels: the pitch has its own, down to FLOOR_PITCH, whatever stands on it; all else (players, kits, stands) follows it down by its LESS-th
// power only, and comes up by its own measure when that is dark. The pixel shader takes one or the other by how far green leads (P145).
// 213 (P152): what was taken for the light of all else had the pitch's points in it, so with a pitch in view a stand kept what the camera made of it: 52 to 98 of 255 (5 to 95 % of the
// pictures of the 212 video with a stand in them), "the crowd has other colours". The points that are neither pitch nor bright now have sums of their own, and where they are a quarter
// of the picture they are brought to one light (STAND), up to STAND_TOP and down to STAND_LOW: 64 to 91. With the pitch over half of the picture (play) nothing goes down for it.
#ifdef LIGHT
layout(local_size_x=108) in;
layout(push_constant) uniform K { uint close; } kind_;
#endif
#ifndef SEEN
layout(set=0,binding=0) uniform sampler2D picture;
#endif
#ifndef LIGHT
layout(location=7) flat out vec4 level;   // the level; twice the pictures since the last cut plus the kind, 0 to 1; six parts' means, three to a number. With -DSEEN the second is the pitch's level
#ifdef TURNED
layout(push_constant) uniform P { vec4 m; vec2 t; } pc;
layout(location=0) out vec2 uv;
#endif
#endif
#ifndef SEEN
const vec3 Y=vec3(0.2126,0.7152,0.0722);
layout(constant_id=0) const float TONE=1.0;   // the defaults are overwritten in the words: MC7_FC_LEVEL / 100
layout(constant_id=1) const float SCENE=1.0;  // MC7_FC_SCENE / 100, of TONE
layout(constant_id=4) const float LIFT=0.0;   // MC7_FC_RAISE / 100, of PITCH: a darker pitch is brought up to it; 0 off
const float PITCH=0.135;                // light: what the pitch may have at most (the play camera: 0.14 to 0.16)
const float MID=0.110,DIM=0.093;        // and a picture without one, in its points that are not bright: at most; at least, times LIFT (0.100 with 1.08)
#endif
const float FLOOR=0.45,RISE=1.5,RISE_PLAIN=1.4,FLOOR_PITCH=0.30;
#ifndef SEEN
const float CUT=0.025,CUT_KIND=0.015;   // of the scale, the six parts from one picture to the next; the second when another kind is due
const float STILL=0.015,STEP=0.012,SNAP=0.06;     // the difference let be; the most a picture moves the level by; the cut that sets it
vec3 parts(float v){ return vec3(mod(v,256.0),mod(floor(v/256.0),256.0),floor(v/65536.0)); }
float pack(vec3 v){ return dot(floor(clamp(v,0.0,1.0)*255.0+0.5),vec3(1.0,256.0,65536.0)); }
vec3 light(vec3 c){ return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),greaterThan(c,vec3(0.04045))); }
// The s for which s*s*l/(1+(s*s-1)*l), the pixel shader's tone, takes the screen value of light m to that of light t; white stays white (until 199 it
// ended at s when the picture came down, and with it the sky, the cards and the shirts from one camera to the next). 199: up to `cap` for a dark pitch,
// and not one that fades in or out.
float rise(float m,float t,float cap){
  if(!(m<t)||!(m>0.0))return 1.0;
  float M=pow(m,1.0/2.2),T=pow(t,1.0/2.2);
  return mix(1.0,min(sqrt(T*(1.0-M)/(M*(1.0-T))),cap),smoothstep(0.015,0.045,m));
}
float hold(float m,float t){
  if(!(m>t))return 1.0;
  float M=pow(m,1.0/2.2),T=pow(t,1.0/2.2);
  return sqrt(T*(1.0-M)/max(M*(1.0-T),1e-6));
}
const vec2 BOARD=vec2(0.03,0.10);        // the share of the picture from which bright green is a pitch
float mid=0.0,most=0.0,pitch=0.0,weight=0.0,blaze=0.0,lit=0.0,side=0.0,sides=0.0;vec3 top=vec3(0.0),low=vec3(0.0);
vec3 look(int x,int y){ return clamp(textureLod(picture,(vec2(x,y)+0.5)/vec2(48.0,27.0),0.0).xyz,0.0,1.0); }
void point(vec3 shown,int x,int y,float of){
  vec3 c=light(shown);
  float l=dot(c,Y),gr=c.y/max(c.x,1e-4),bg=c.z/max(c.y,1e-4);
  // grass: green over red, little blue; not pure green; as bright as a lit board: apart. Near white the game washes it out (0.94 0.99 0.64 of the screen): less lead and more blue
  // will do. Without any lead it is not to be told from a referee's yellow shirt, washed out too (0.99 0.99 0.75 both).
  float out_=smoothstep(0.7,0.9,l);vec4 e=mix(vec4(1.08,1.3,0.36,0.5),vec4(1.02,1.12,0.48,0.64),out_);
  float k=of*smoothstep(e.x,e.y,gr)*(1.0-smoothstep(2.2,3.0,gr))*(1.0-smoothstep(e.z,e.w,bg))*smoothstep(0.004,0.012,l),h=k*smoothstep(0.55,0.7,l);
  float u=of*(1.0-smoothstep(0.30,0.50,l)),v=u*(1.0-k); k-=h; side+=v*l; sides+=v;
  mid+=u*l; most+=u; pitch+=k*l; weight+=k; blaze+=h*l; lit+=h;
  vec3 at=sqrt(l)*vec3(equal(ivec3(x/16),ivec3(0,1,2)));if(y<14)top+=at;else low+=at;
}
#endif
#ifdef LIGHT
const float NEAR=0.04,SAME=0.08,DOWN=0.5,UP=0.3,LESS=0.15;
const float STAND=0.0852,STAND_LOW=0.85,STAND_TOP=1.45;   // times TONE (0.098 with 1.15)
bool graphic(vec3 a,vec3 b){ vec3 d=abs(a-b); return max(a.x,max(a.y,a.z))>=0.55&&max(b.x,max(b.y,b.z))>=0.55&&max(d.x,max(d.y,d.z))<=0.0045; }
shared vec4 sums[108];shared vec3 part[108][2];shared vec4 high[108];
#endif
#ifdef HELD
// one picture on from `at` towards what is asked for; last: what the picture before asked for (the compute shader knows it)
float go(float at,float now,float last){
  float d=now-at,x=max(abs(d)-STILL,0.0);
  float by=clamp(0.03*d+0.15*sign(d)*x,-STEP,STEP);
#ifdef LIGHT
  if(abs(d)>NEAR&&abs(now-last)<=SAME)by=sign(d)*max((d<0.0?DOWN:UP)*(abs(d)-NEAR),abs(by));
#endif
  return at+by;
}
#endif
void main(){
#ifndef LIGHT
  vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
  gl_Position=vec4(p*2.0-1.0,0.0,1.0);
#ifdef TURNED
  uv=vec2(dot(pc.m.xy,p),dot(pc.m.zw,p))+pc.t;
#endif
#endif
#ifdef SEEN
  vec4 v=State(uvec2(LOW,HIGH)).v;float g=State(uvec2(LOW,HIGH)).w.z;
  bool ok=v.x>=FLOOR&&v.x<=RISE;                            // nothing measured yet, or not a number: the picture as it is
  level=ok?vec4(v.x,g>=FLOOR_PITCH&&g<=RISE?g:v.x,v.zw):vec4(1.0,1.0,0.0,0.0);
#else
#ifdef LIGHT
  int me=int(gl_LocalInvocationIndex);
  vec3 c[12];
  for(int i=0;i<12;i++)c[i]=look((me*12+i)%48,me/4);
  for(int i=0;i<12;i++)point(c[i],(me*12+i)%48,me/4,(i>0&&graphic(c[i],c[i-1]))||(i<11&&graphic(c[i],c[i+1]))?0.0:1.0);
  sums[me]=vec4(mid,most,pitch,weight);high[me]=vec4(blaze,lit,side,sides);part[me][0]=top;part[me][1]=low;
  memoryBarrierShared();barrier();
  if(me!=0)return;
  for(int i=1;i<108;i++){vec4 a=sums[i];mid+=a.x;most+=a.y;pitch+=a.z;weight+=a.w;blaze+=high[i].x;lit+=high[i].y;side+=high[i].z;sides+=high[i].w;top+=part[i][0];low+=part[i][1];}
  const float kind_is=kind_.close==1u?1.0:0.0;
#else
  for(int y=0;y<27;y++)for(int x=0;x<48;x++)point(look(x,y),x,y,1.0);
  const float kind_is=gl_InstanceIndex==1?1.0:0.0;
#endif
  float field=smoothstep(BOARD.x,BOARD.y,lit/1296.0);weight+=lit*field;
  mid/=max(most,1e-3); pitch=(pitch+blaze*field)/max(weight,1e-3);
  float share=smoothstep(0.06,0.3,weight/1296.0),kind=kind_is,age=0.0;
  float a=pack(top/224.0),b=pack(low/208.0);
#ifdef HELD
  vec4 was=State(uvec2(LOW,HIGH)).v;
  bool cut=false,have=was.x>=FLOOR&&was.x<=RISE&&was.y>=0.0&&was.y<=2001.0;      // false for not a number
  if(have){
    float last=floor(was.y*0.5),old=clamp(was.y-2.0*last,0.0,1.0);
    vec3 d=abs(parts(a)-parts(was.z))+abs(parts(b)-parts(was.w));
    float far=(d.x+d.y+d.z)/1530.0;
    cut=far>=SNAP&&last>=1.0;
    if(far<=(old==kind?CUT:CUT_KIND)){               // the same shot
      age=min(last+1.0,1000.0);
      if(age>=5.0)kind=clamp(kind,old-1.0/45.0,old+1.0/45.0);         // (the kind can come a picture or two after the cut)
    }
  }
#endif
  // exact beside the count of pictures in one number
  kind=min(floor(kind*1024.0+0.5)/1024.0,1.0);
  float tone=TONE*mix(1.0,SCENE,kind),up=min(LIFT,tone),stay=1.0;
#ifdef HELD
  if(have)stay=was.x;
#endif
  float seen=smoothstep(0.04,0.12,most/1296.0),own=hold(mid,MID*tone)*rise(mid,DIM*up,RISE_PLAIN),grass=hold(pitch,PITCH*tone)*rise(pitch,PITCH*up,RISE);
#ifdef LIGHT
  grass=clamp(grass,FLOOR_PITCH,RISE);
  float now=clamp(mix(mix(stay,own,seen),grass<1.0?pow(grass,LESS)*max(own,1.0):max(grass,own),share),FLOOR,RISE);
  // the stands, players before them included, towards one light
  side/=max(sides,1e-3);float to_=STAND*tone;
  float even=1.0;
  if(side>to_)even=hold(side,to_);
  else if(LIFT>0.0&&side>0.0){float M=pow(side,1.0/2.2),T=pow(to_,1.0/2.2);even=mix(1.0,min(sqrt(T*(1.0-M)/(M*(1.0-T))),STAND_TOP),smoothstep(0.006,0.020,side));}
  even=max(even,mix(min(now,STAND_LOW),now,smoothstep(0.48,0.58,weight/1296.0)));
  now=clamp(mix(now,even,smoothstep(0.12,0.26,sides/1296.0)),FLOOR,RISE);
  vec4 last=State(uvec2(LOW,HIGH)).w;bool two=have&&last.z>=FLOOR_PITCH&&last.z<=RISE;
  float field_now=clamp(mix(mix(two?last.z:now,now,seen),grass,smoothstep(0.03,0.10,weight/1296.0)),FLOOR_PITCH,RISE);
  float to=now,field_to=field_now;
  if(have&&!cut){to=clamp(go(was.x,now,last.x),FLOOR,RISE);if(two)field_to=clamp(go(last.z,field_now,last.w),FLOOR_PITCH,RISE);}
#else
  float now=clamp(mix(mix(stay,own,seen),grass,share),FLOOR,RISE),to=now;
#ifdef HELD
  if(have&&!cut)to=clamp(go(was.x,now,-1.0),FLOOR,RISE);
#endif
#endif
#ifdef LIGHT
  State(uvec2(LOW,HIGH)).w=vec4(now,most/1296.0,field_to,field_now);
  State(uvec2(LOW,HIGH)).v=vec4(to,2.0*age+kind,a,b);
#else
  level=vec4(to,2.0*age+kind,a,b);
#endif
#endif
}
