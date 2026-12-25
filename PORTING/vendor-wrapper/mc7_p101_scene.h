/* SPDX-License-Identifier: GPL-3.0-or-later
 * P101 (118.40.179): what FC 27 draws, read from its render passes: the menus' 3D
 * scene zoomed to the 20:9 frame, and which picture is a replay.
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
 * Replays and close shots. The kind of the scene shown last goes to the host's present,
 * a frame or two later on another thread, which picks its curve by it (mc7_p103_present.h).
 *
 * Resolution: 178 to 180 scaled the GPU times the game reads to steer the size it
 * draws. The size then jumped between 1000 and 1824 wide all the time and the user
 * asked for the game's and the launcher's own choice (118.40.181): all of it is gone. */
#ifndef MC7_P101_SCENE_H
#define MC7_P101_SCENE_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
#include "mc7_p103_present.h"   /* the depths that name a curve */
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
typedef struct{uint32_t prepass;int pending,shown;}p101_seq;   /* width of the depth pass, the scene not shown yet, the one shown last */
/* The next pass of about the screen's shape: a scene of one of three kinds, the triangle that shows it, or neither. */
static inline int p101_step(p101_seq *s,uint32_t kind,uint32_t width){
 if((kind&(P101_NO_COLOR|P101_D32|P101_DEPTH_CLEAR))==(P101_NO_COLOR|P101_D32)){s->prepass=width;return P101_OTHER;}
 if((kind&P101_HDR)&&(kind&P101_COLOR_CLEAR)&&(kind&(P101_D32S8|P101_D32))){
  const int scene=kind&P101_D32S8?P101_SCENE_MENU:s->prepass==width?P101_SCENE_CLOSE:P101_SCENE_PLAY;
  s->prepass=0;s->pending=scene;
  return scene;
 }
 if(s->pending&&(kind&P101_U8)&&!(kind&P101_DEPTH)&&width>=1280){s->shown=s->pending;s->pending=0;return P101_SHOW;}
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
/* The depth of the present's viewport: the curve of the scene shown last, or 0 (no curve) for a menu and when none was
 * shown for half a second and P103_PICTURES pictures (videos, loading screens). 186: the two times come from two threads, and the
 * recording one may have written shown_ms after the present read its clock: the difference was then below zero, so huge, and one
 * picture of the match went out bright, as the game made it. Without the count a stall of the game did the same to the picture after it. */
#define P103_PICTURES 12u
static inline bool p103_lapsed(uint64_t shown_ms,uint64_t now_ms,unsigned pictures){return now_ms>shown_ms&&now_ms-shown_ms>500&&pictures>P103_PICTURES;}
static inline float p103_depth(int scene,float weight,uint64_t shown_ms,uint64_t now_ms,unsigned pictures){
 if((scene!=P101_SCENE_PLAY&&scene!=P101_SCENE_CLOSE)||p103_lapsed(shown_ms,now_ms,pictures))return 0;
 return P101_Z_PLAY+(weight<0?0:weight>1?1:weight)*P101_Z_SPAN;
}
/* 214: what level.vert's compute shader is told of the picture before it is put on the screen (its kind_); since: the pictures put there since the last scene, this one not */
static inline uint32_t p103_is(int scene,uint64_t shown_ms,uint64_t now_ms,unsigned since){
 if(scene!=P101_SCENE_PLAY&&scene!=P101_SCENE_CLOSE)return 8u;
 return (scene==P101_SCENE_CLOSE?1u:0u)|(!since?2u:0u)|(p103_lapsed(shown_ms,now_ms,since+1u)?4u:0u);
}
/* How much of the replays' curve the shown scene gets, 0 to 1: all of it at once, gone over eight frames, so that a
 * shot whose prepass comes and goes does not flicker. */
static inline float p101_weight(float was,int scene){
 if(scene==P101_SCENE_CLOSE)return 1;
 if(scene!=P101_SCENE_PLAY)return 0;
 return was>0.125f?was-0.125f:0;
}
#endif
