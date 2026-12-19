/* argv: fmt(8,9 bc6; 10 bc7) w h in out ; out: bc7 RGBA8 bytes, bc6 float RGBA */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "util/u_math.h"
#include "util/half_float.h"
static float util_format_linear_to_srgb_float(float x){return x;}
static uint8_t util_format_linear_to_srgb_8unorm(float x){return (uint8_t)x;}
static float util_format_srgb_to_linear_float(float x){return x;}
#include "texcompress_bptc_tmp.h"
int main(int c, char **v){int fmt=atoi(v[1]),w=atoi(v[2]),h=atoi(v[3]);FILE*f=fopen(v[4],"rb");fseek(f,0,2);long n=ftell(f);rewind(f);uint8_t*in=malloc(n);if(fread(in,1,n,f)!=(size_t)n)return 1;fclose(f);
 int bw=(w+3)/4;
 if(fmt==10){uint8_t*o=malloc(w*h*4);decompress_rgba_unorm(w,h,in,bw*16,o,w*4);f=fopen(v[5],"wb");fwrite(o,1,w*h*4,f);fclose(f);}
 else{float*o=malloc(w*h*16);decompress_rgb_float(w,h,in,bw*16,o,w*16,fmt==9);f=fopen(v[5],"wb");fwrite(o,1,w*h*16,f);fclose(f);}
 return 0;}
