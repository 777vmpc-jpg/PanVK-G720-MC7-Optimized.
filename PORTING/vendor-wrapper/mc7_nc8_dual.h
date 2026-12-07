/* SPDX-License-Identifier: GPL-3.0-or-later
 * NC8: reuse the bounded two-vec4 output remap from the earlier FC sidecar.
 * No synthesized colour, no blend-factor substitution. Pipeline gating
 * and SPIR-V validation are the caller's responsibility.
 */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static inline int mc7_nc8_target(uint64_t h) {
    return h == UINT64_C(0x447b673fb63da36f) || h == UINT64_C(0x3eb031d7ba5afc5f);
}
static uint32_t *mc7_nc8_dual_words(const uint32_t *w,size_t n,size_t *on){
    *on=0;
    if(!w)return NULL;
    if(n<5||n>1048576||w[0]!=0x07230203u||!w[3]||w[3]>1048576)return NULL;
    uint32_t bound=w[3],out0=0,out1=0;size_t loc1=0;
    unsigned entries=0;uint32_t *loc=malloc((size_t)bound*4),*ptr=calloc(bound,4),
        *vec=calloc(bound,4),*var=calloc(bound,4);
    unsigned char *flt=calloc(bound,1);
    uint32_t *res=NULL;
    if(!loc||!ptr||!vec||!var||!flt)goto done;
    for(uint32_t k=0;k<bound;k++)loc[k]=UINT32_MAX;
    for(size_t i=5;i<n;){
        unsigned wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)goto done;
        if(op==15){if(wc<4||w[i+1]!=4)goto done;entries++;}
        if(op==71&&wc>=3){
            uint32_t id=w[i+1],d=w[i+2];if(id>=bound)goto done;
            if(d==32||d==31)goto done; /* Index, Component */
            if(d==30){if(wc!=4||loc[id]!=UINT32_MAX)goto done;loc[id]=w[i+3];}
        }
        if((op==73||op==74||op==75))goto done; /* decoration groups */
        if(op==22&&wc==3&&w[i+1]<bound&&w[i+2]==32)flt[w[i+1]]=1;
        if(op==23&&wc==4&&w[i+1]<bound&&w[i+2]<bound&&w[i+3]==4)vec[w[i+1]]=w[i+2];
        if(op==32&&wc==4&&w[i+1]<bound&&w[i+3]<bound&&w[i+2]==3)ptr[w[i+1]]=w[i+3];
        if(op==59&&wc>=4&&w[i+3]==3){if(w[i+1]>=bound||w[i+2]>=bound)goto done;var[w[i+2]]=w[i+1];}
        i+=wc;
    }
    if(entries!=1)goto done;
    for(uint32_t k=1;k<bound;k++)if(var[k]&&loc[k]!=UINT32_MAX){
        if(!ptr[var[k]]||!vec[ptr[var[k]]]||!flt[vec[ptr[var[k]]]])goto done;
        if(loc[k]==0&&!out0)out0=k;
        else if(loc[k]==1&&!out1)out1=k;
        else goto done;
    }
    if(!out0||!out1)goto done;
    for(size_t i=5;i<n;i+=w[i]>>16)
        if((w[i]&65535u)==71&&(w[i]>>16)==4&&w[i+1]==out1&&w[i+2]==30){loc1=i;break;}
    if(!loc1)goto done;
    res=malloc((n+4)*4);if(!res)goto done;
    memcpy(res,w,(loc1+4)*4);res[loc1+3]=0;
    res[loc1+4]=(4u<<16)|71u;res[loc1+5]=out1;res[loc1+6]=32;res[loc1+7]=1;
    memcpy(res+loc1+8,w+loc1+4,(n-loc1-4)*4);
    *on=n+4;
done:
    free(loc);free(ptr);free(vec);free(var);free(flt);return res;
}
