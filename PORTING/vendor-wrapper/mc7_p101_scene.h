/* SPDX-License-Identifier: GPL-3.0-or-later
 * P101 (118.40.179): what FC 27 draws, read from its render passes: the menus' 3D
 * scene zoomed to the 20:9 frame, and the resolution of play and replays.
 *
 * Passes (178 GPU profile). The scene is one pass a frame that clears an HDR colour
 * image (R11G11B10): with D32S8 depth in the front end, D32 in the match. Replays,
 * cutscenes and close shots draw their depth first, in a D32 pass without colour that
 * does not clear; the pitch view does not have it. The finished scene then goes
 * through one triangle into an 8-bit image without depth, and text and panels follow.
 *
 * Menus. The front end's scene is made for 16:9: under the 20:9 camera it ends at
 * 0.79 to 0.81 of the frame, and the text (P52 widens it) no longer stands where the
 * players leave room. 178 stretched the room alone: the players stayed behind the
 * crests, in front of a room 1.29 times too wide. Here nothing in the scene is
 * changed: the triangle that shows it gets a viewport 1.27 times the frame's size in
 * both directions, so room, players and light grow together, keep their shape and
 * come to stand beside the text again. A little of the top and bottom is cut, less at
 * the bottom (feet). MC7_FC_MENU_FILL3=0 off, MC7_FC_MENU_ZOOM=<percent>.
 *
 * Resolution. The game picks its own from GPU times (mc7_p99_gpu_time.h). 178's fixed
 * factor of 2.1 kept 1000x568, its smallest, through nearly the whole match. 179 let
 * the factor follow the frame rate, too timidly: its log shows 59.6 fps at 1000 wide
 * and the factor still at 191 to 209 %, where the game does not go up again. The game
 * holds its size over a wide range of times (it stays at 1920 at 22 ms and at 1000 at
 * 26), so 118.40.180 steers by the size itself: there is a wanted width, the factor
 * goes down while the scene is narrower and up while it is wider, and rests when they
 * meet. The profiles say what width costs in play: 13 to 14 ms at 1000, 16.5 to 18 at
 * 1920. Play wants 1472, not less than 1328; replays and close shots 1328, not less
 * than 1176. The wanted width moves one size at a time with the frame rate.
 * Replays need a factor under 100: the real time alone, 33 ms, sent the 177 run's to
 * 1000 wide. What keeps their frame rate is the wanted width, one size down for each
 * four seconds under 27 fps.
 * MC7_FC_GPU_SCALE=<percent> fixes the factor for both, 100 off. */
#ifndef MC7_P101_SCENE_H
#define MC7_P101_SCENE_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
/* bits of a render pass' first subpass, from mc7_narrow_rt.h */
enum{P101_D32S8=1,P101_D32=2,P101_DEPTH_CLEAR=4,P101_NO_COLOR=8,P101_COLOR_CLEAR=16,P101_DEPTH=32,P101_HDR=64,P101_U8=128};
static inline uint32_t p101_kind(VkFormat color,bool cclear,VkFormat depth,bool dclear){
 uint32_t k=0;
 if(color==VK_FORMAT_UNDEFINED)k|=P101_NO_COLOR;
 else if(cclear)k|=P101_COLOR_CLEAR;
 if(color==VK_FORMAT_B10G11R11_UFLOAT_PACK32)k|=P101_HDR;
 if(color==VK_FORMAT_R8G8B8A8_UNORM||color==VK_FORMAT_R8G8B8A8_SRGB||color==VK_FORMAT_B8G8R8A8_UNORM||color==VK_FORMAT_B8G8R8A8_SRGB)k|=P101_U8;
 if(depth!=VK_FORMAT_UNDEFINED){k|=P101_DEPTH|(dclear?P101_DEPTH_CLEAR:0u);if(depth==VK_FORMAT_D32_SFLOAT_S8_UINT)k|=P101_D32S8;if(depth==VK_FORMAT_D32_SFLOAT)k|=P101_D32;}
 return k;
}
enum{P101_OTHER=0,P101_SCENE_MENU,P101_SCENE_PLAY,P101_SCENE_CLOSE,P101_SHOW};
typedef struct{bool prepass,pending;}p101_seq;
/* The next pass of about the screen's shape: a scene of one of three kinds, the triangle that shows a menu's scene, or neither. */
static inline int p101_step(p101_seq *s,uint32_t kind,uint32_t width){
 if((kind&(P101_NO_COLOR|P101_D32|P101_DEPTH_CLEAR))==(P101_NO_COLOR|P101_D32)&&width>=960){s->prepass=true;return P101_OTHER;}
 if((kind&P101_HDR)&&(kind&P101_COLOR_CLEAR)&&(kind&(P101_D32S8|P101_D32))){
  const bool close=s->prepass,menu=(kind&P101_D32S8)!=0;
  s->prepass=false;s->pending=menu;
  return menu?P101_SCENE_MENU:close?P101_SCENE_CLOSE:P101_SCENE_PLAY;
 }
 if(s->pending&&(kind&P101_U8)&&!(kind&P101_DEPTH)&&width>=1280){s->pending=false;return P101_SHOW;}
 return P101_OTHER;
}
/* MC7_FC_MENU_ZOOM: percent, 101 to 160; 0 or 100 off (100 returned) */
static inline uint32_t p101_zoom_percent(const char *s){
 if(!s||!*s)return 127;
 char *end;const long v=strtol(s,&end,10);
 if(*end||v<0)return 127;
 return v<=100?100u:v>160?160u:(uint32_t)v;
}
/* The same viewport, larger about its middle, its content a twentieth of the height up (y grows downwards, also with a negative height). */
static inline VkViewport p101_zoom(VkViewport v,uint32_t percent){
 const float z=(float)percent/100.0f,h=v.height<0?-v.height:v.height;
 VkViewport o=v;
 o.x=v.x-(z-1.0f)*0.5f*v.width;o.width=v.width*z;
 o.y=v.y-(z-1.0f)*0.5f*v.height-0.05f*h;o.height=v.height*z;
 return o;
}
/* The factor of the GPU times the game sees. */
enum{P101_STEER_MS=500,P101_JUDGE=8,P101_SIZES=7};
static const uint16_t p101_size[P101_SIZES]={1000,1176,1328,1472,1592,1712,1824};   /* what the game uses, besides 1920 */
typedef struct{
 uint64_t start,hold[2];      /* the window's start; no larger size wanted before this time */
 uint32_t frames,close,run,wait[2];
 uint64_t width;              /* sum of the frames' scene widths */
 uint32_t pct[2];             /* [0] play, [1] replays and close shots */
 uint32_t aim[2];             /* the wanted size, an index of p101_size */
 struct{uint32_t n,there;uint64_t frames,ms;}judge[2];   /* windows since the last verdict on the wanted size */
 int mode;
 uint32_t fps10,avg;bool news;/* the last window, for the log */
}p101_pace;
static inline void p101_pace_init(p101_pace *p){memset(p,0,sizeof *p);p->pct[0]=150;p->pct[1]=130;p->aim[0]=3;p->aim[1]=2;p->wait[0]=p->wait[1]=10000;}
/* One scene pass of the match; the factor from now on. Not thread safe. */
static inline uint32_t p101_frame(p101_pace *p,uint32_t width,bool close,uint64_t now){
 static const struct{uint32_t low,high,least,most;int floor;}want[2]={{530,580,2,5,100},{270,370,1,3,60}};
 if(close!=(p->mode==1)){if(++p->run>=6){p->mode=close;p->run=0;p->start=0;}}else p->run=0;
 if(!p->start||now<p->start||now-p->start>4u*P101_STEER_MS){p->start=now;p->frames=p->close=0;p->width=0;return p->pct[p->mode];}
 p->frames++;p->close+=close;p->width+=width;
 const uint64_t dt=now-p->start;
 if(dt<P101_STEER_MS)return p->pct[p->mode];
 const uint32_t fps=(uint32_t)((uint64_t)p->frames*10000u/dt),avg=(uint32_t)(p->width/p->frames),c=p->close*10u,frames=p->frames;
 const int m=c>=p->frames*9u?1:c<=p->frames?0:-1;      /* a mixed window teaches nothing */
 p->start=now;p->frames=p->close=0;p->width=0;p->fps10=fps;p->avg=avg;
 if(m<0||fps<180)return p->pct[p->mode];               /* loading is not the GPU's doing */
 /* steer: a twelfth of the way or so in each half second */
 const int off=(int)avg-(int)p101_size[p->aim[m]];
 if(off<-70||off>70){
  int step=off/24;step=step>16?16:step<-16?-16:step>0&&step<5?5:step<0&&step>-5?-5:step;
  const int v=(int)p->pct[m]+step;p->pct[m]=(uint32_t)(v<want[m].floor?want[m].floor:v>230?230:v);
 }
 /* judge: with the scene at the wanted size, does the frame rate hold? */
 p->judge[m].n++;p->judge[m].there+=off>=-100&&off<=100;p->judge[m].frames+=frames;p->judge[m].ms+=dt;
 if(p->judge[m].n<P101_JUDGE)return p->pct[p->mode];
 const uint32_t f=(uint32_t)(p->judge[m].frames*10000u/p->judge[m].ms);const bool there=p->judge[m].there*4>=P101_JUDGE*3;
 memset(&p->judge[m],0,sizeof p->judge[m]);
 if(f<want[m].low&&(there||off>0)){
  if(p->aim[m]>want[m].least){p->aim[m]--;p->news=true;}
  p->hold[m]=now+p->wait[m];if(p->wait[m]<80000)p->wait[m]*=2;   /* each time a size did not hold, the next try waits longer */
 }else if(f>=want[m].high&&there&&p->aim[m]<want[m].most&&now>=p->hold[m]){p->aim[m]++;p->hold[m]=now+10000;p->news=true;}
 return p->pct[p->mode];
}
#endif
