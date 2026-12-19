#pragma once
#include <stdint.h>
#include <string.h>
static inline float _mesa_half_to_float(uint16_t h){uint32_t s=(h>>15)&1,e=(h>>10)&31,m=h&1023,f;if(e==0){if(m==0)f=s<<31;else{e=127-15+1;while(!(m&1024)){m<<=1;e--;}m&=1023;f=(s<<31)|(e<<23)|(m<<13);}}else if(e==31)f=(s<<31)|(255u<<23)|(m<<13);else f=(s<<31)|((e-15+127)<<23)|(m<<13);float r;memcpy(&r,&f,4);return r;}
static inline uint16_t _mesa_float_to_half(float x){(void)x;return 0;}
#define FP16_ONE 0x3c00
