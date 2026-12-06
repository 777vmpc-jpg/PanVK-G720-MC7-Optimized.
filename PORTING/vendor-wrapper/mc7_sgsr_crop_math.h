/* P46: exact NXNative 663e598b3c93 SGSR presentation shader.
 * No game shader modifications. Only its documented 80-byte push block. */
#pragma once
#include "mc7_present_balance.h"
#include <math.h>
static bool p46_crop_sgsr(uint32_t words[20]){
    float f[14];memcpy(f,words+6,sizeof f);
    float dw=f[0],dh=f[1],tw=f[8],th=f[9],uw=f[4],vh=f[5];
    if(!isfinite(dw)||!isfinite(dh)||!isfinite(tw)||!isfinite(th)||!isfinite(uw)||!isfinite(vh)||
       !isfinite(f[2])||!isfinite(f[3])||dw<=0||dh<=0||tw<=0||th<=0||uw<=0||vh==0||
       uw>1.001f||fabsf(vh)>1.001f)return false;
    float sw=uw*tw,sh=fabsf(vh)*th,ratio=(dw/dh)/(sw/sh);
    if(!isfinite(ratio)||ratio<0.4f||ratio>2.5f||fabsf(ratio-1.0f)<0.001f)return false;
    if(ratio>1){float v=vh*(float)mc7_p47_keep(ratio);f[3]+=(vh-v)*0.5f;f[5]=v;}
    else {float u=uw*(float)mc7_p47_keep(1.0/ratio);f[2]+=(uw-u)*0.5f;f[4]=u;}
    memcpy(words+6,f,sizeof f);return true;
}
