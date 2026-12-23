/* SPDX-License-Identifier: GPL-3.0-or-later
 * P99 (118.40.177): FC 27's own dynamic resolution, given a little head room.
 *
 * Docked, the 173-176 logs show scene images of 1824x1024 down to 1176x664 and a
 * GPU time that stays at 17-18 ms in play: the game seems to pick its resolution
 * to fill a 60 Hz frame, so any time saved turns into resolution and nothing is
 * left for the panel's deadline. The host gives the game GPU time stamps
 * (DM_NVN_GPU_TS=segment) from a query pool of their own, 8 slots of 128. These
 * read stamps are scaled, so the game sees longer GPU work and goes to a lower
 * resolution sooner. Only differences matter to the host (completion time less
 * the GPU time to the submission's last stamp), so a plain factor is enough.
 * 118.40.178: 210 instead of 125. The 177 log shows where the game's limit is: its
 * scene stays at 1920x1080 while the stamps it reads say 22 ms (18 ms in play), and
 * settles between 1328x752 and 1712x960 where they say 31 to 33: it fills a 33 ms
 * frame, also in play. Seen 2.1 times longer, that budget is 16 ms of real time.
 * 118.40.179: too much. 178 played at 1000x568, the smallest size, nearly all the
 * time, with 13 to 14 ms of GPU work: 60 fps and a blurred picture. The factor now
 * moves with the result (mc7_p101_scene.h). A factor that changes would tear the
 * differences between stamps apart, so it is a clock's speed instead: p99_map keeps
 * the clock continuous and never changes the value of a stamp it has already given.
 * 118.40.180: steered by the scene's size, in replays also below 100.
 * The host's own statistics, ADPF reports and profiler use other pools.
 */
#ifndef MC7_P99_GPU_TIME_H
#define MC7_P99_GPU_TIME_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
enum{P99_SLOTS=8,P99_SLOT_QUERIES=128,P99_AUTO=0,P99_SIZES=16,P99_SEGS=16};
/* MC7_FC_GPU_SCALE: percent the game sees, 100 (off) to 300. Anything else: follow the frame rate. */
static inline uint32_t p99_percent(const char *s){
 if(!s||!*s)return P99_AUTO;
 char *end;long v=strtol(s,&end,10);
 if(*end||v<0)return P99_AUTO;
 return v<=100?100u:v>300?300u:(uint32_t)v;
}
/* The pool the host keeps for the game's stamps: its size tells it from the others. */
static inline bool p99_pool(const VkQueryPoolCreateInfo *ci){
 return ci&&ci->queryType==VK_QUERY_TYPE_TIMESTAMP&&ci->queryCount==(uint32_t)P99_SLOTS*P99_SLOT_QUERIES;
}
/* ticks*pct/100 without overflow; 0 (no stamp, to the host) stays 0. */
static inline uint64_t p99_scale(uint64_t t,uint32_t pct){return t/100u*pct+t%100u*pct/100u;}
/* The game's clock: straight pieces, each with its own speed, the newest last. Not thread safe. */
typedef struct{struct{uint64_t t,out;uint32_t pct;}s[P99_SEGS];unsigned n;uint64_t seen;}p99_clock;
static inline uint64_t p99_at(const p99_clock *c,uint64_t t){
 unsigned i=c->n;while(i>1&&t<c->s[i-1].t)i--;
 if(t>=c->s[i-1].t)return c->s[i-1].out+p99_scale(t-c->s[i-1].t,c->s[i-1].pct);
 const uint64_t back=p99_scale(c->s[0].t-t,c->s[0].pct);   /* older than all that is kept */
 return back<c->s[0].out?c->s[0].out-back:1;
}
/* A stamp on that clock; the speed is pct from the newest stamp seen so far on. */
static inline uint64_t p99_map(p99_clock *c,uint64_t t,uint32_t pct){
 if(!t)return 0;
 if(!c->n){c->s[0].t=0;c->s[0].out=0;c->s[0].pct=pct;c->n=1;}
 else if(c->s[c->n-1].pct!=pct){
  const uint64_t out=p99_at(c,c->seen);
  if(c->s[c->n-1].t==c->seen)c->n--;                        /* nothing newer was read at the last speed */
  if(c->n==P99_SEGS){memmove(c->s,c->s+1,sizeof c->s-sizeof c->s[0]);c->n--;}
  c->s[c->n].t=c->seen;c->s[c->n].out=out;c->s[c->n].pct=pct;c->n++;
 }
 if(t>c->seen)c->seen=t;
 return p99_at(c,t);
}
/* The results of one successful read: only the plain 64-bit form the host uses. */
static inline bool p99_results(void *data,size_t size,uint32_t n,VkDeviceSize stride,VkQueryResultFlags f,p99_clock *c,uint32_t pct){
 if(f!=VK_QUERY_RESULT_64_BIT||!data||!n||(n>1&&stride<8))return false;
 for(uint32_t i=0;i<n;i++){
  if((uint64_t)i*stride+8>size)return false;
  uint64_t t;char *p=(char *)data+(size_t)(i*stride);memcpy(&t,p,8);t=p99_map(c,t,pct);memcpy(p,&t,8);
 }
 return true;
}
/* Render area sizes, to see which resolution the game picks. Not thread safe. */
typedef struct{uint32_t w,h,n;}p99_size;
static inline void p99_note(p99_size *s,uint32_t w,uint32_t h){
 unsigned low=0;
 for(unsigned i=0;i<P99_SIZES;i++){
  if(s[i].n&&s[i].w==w&&s[i].h==h){s[i].n++;return;}
  if(s[i].n<s[low].n)low=i;
 }
 s[low]=(p99_size){w,h,1};
}
/* A picture of about the screen's shape, 640 pixels wide or more: a scene pass, not a shadow map. */
static inline bool p99_scene(uint32_t w,uint32_t h){return w>=640&&w<=3840&&h>=360&&(uint64_t)w*10>=(uint64_t)h*16&&(uint64_t)w*10<=(uint64_t)h*23;}
#endif
