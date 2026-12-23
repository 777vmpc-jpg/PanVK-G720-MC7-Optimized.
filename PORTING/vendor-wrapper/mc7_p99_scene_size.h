/* SPDX-License-Identifier: GPL-3.0-or-later
 * P99 (118.40.177): which sizes FC 27 draws its scene in, for the log.
 *
 * 177 to 180 also scaled the GPU time stamps the game reads, to move its own dynamic
 * resolution. The user wants that left to the game and to the launcher's choice of
 * console mode, so 118.40.181 took it out: the stamps pass untouched.
 */
#ifndef MC7_P99_SCENE_SIZE_H
#define MC7_P99_SCENE_SIZE_H
#include <stdint.h>
#include <stdbool.h>
enum{P99_SIZES=16};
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
