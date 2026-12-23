/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_p99_scene_size.h"
int main(void){
 assert(p99_scene(1920,1080)&&p99_scene(1280,720)&&p99_scene(1176,664)&&p99_scene(2400,1080)&&!p99_scene(2048,2048)&&!p99_scene(256,1)&&!p99_scene(480,270));
 p99_size s[P99_SIZES]={0};
 for(int i=0;i<50;i++)p99_note(s,1920,1080);
 for(int i=0;i<30;i++)p99_note(s,1600+(uint32_t)i,900);
 unsigned found=0;for(unsigned i=0;i<P99_SIZES;i++)if(s[i].w==1920)found=s[i].n;
 assert(found==50);
 puts("P99 PASS");return 0;
}
