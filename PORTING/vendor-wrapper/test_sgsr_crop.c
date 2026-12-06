#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "mc7_sgsr_crop_math.h"
static void run(float dw,float dh,float vh,float expected_w,float expected_h){
 uint32_t pc[20]={1,0,0,1,0,0};float f[14]={dw,dh,0,vh<0?1:0,1,vh,1.0f/1920,1.0f/1080,1920,1080,0,0,0,0};memcpy(pc+6,f,sizeof f);
 assert(p46_crop_sgsr(pc));memcpy(f,pc+6,sizeof f);
 assert(fabsf(f[4]-expected_w)<0.0001f);assert(fabsf(f[5]-expected_h)<0.0001f);
 assert(fabsf(f[2]+f[4]*0.5f-0.5f)<0.0001f);
 assert(fabsf(f[3]+f[5]*0.5f-0.5f)<0.0001f);
 assert(pc[0]==1&&pc[3]==1&&f[0]==dw&&f[1]==dh);
}
int main(void){float v=1.08f*(1920.0f/1080)/(2712.0f/1220);run(2712,1220,1,1,v);run(2712,1220,-1,1,-v);run(1280,960,1,0.81f,1);run(2000,1080,1,1,1);uint32_t invalid[20]={0};assert(!p46_crop_sgsr(invalid));puts("P47 balanced SGSR crop PASS");}
